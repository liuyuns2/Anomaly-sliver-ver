#include "backlane/ue5_adapter.hpp"
#include "backlane/ue5_ftext.hpp"
#include "backlane/ue5_assets.hpp"
#include "backlane/ue5_streaming_source_override.hpp"
#include "backlane/thread_local_value.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <cstring>
#include <deque>
#include <initializer_list>
#include <iterator>
#include <limits>
#include <mutex>
#include <new>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <thread>
#include <type_traits>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

namespace backlane {
namespace {

ThreadLocalScalar<const void*> g_active_tick_callback_state;
ThreadLocalScalar<const void*> g_active_ahud_callback_state;
ThreadLocalScalar<const void*> g_active_ahud_subscription_state;

class ActiveTickCallbackScope final {
public:
    explicit ActiveTickCallbackScope(const void* state) noexcept
        : previous_(g_active_tick_callback_state.Get()) {
        g_active_tick_callback_state.Set(state);
    }

    ActiveTickCallbackScope(const ActiveTickCallbackScope&) = delete;
    ActiveTickCallbackScope& operator=(const ActiveTickCallbackScope&) = delete;

    ~ActiveTickCallbackScope() {
        g_active_tick_callback_state.Set(previous_);
    }

private:
    const void* previous_{};
};

class ActiveAhudCallbackScope final {
public:
    ActiveAhudCallbackScope(const void* state, const void* subscription) noexcept
        : previous_state_(g_active_ahud_callback_state.Get()),
          previous_subscription_(g_active_ahud_subscription_state.Get()) {
        g_active_ahud_callback_state.Set(state);
        g_active_ahud_subscription_state.Set(subscription);
    }

    ActiveAhudCallbackScope(const ActiveAhudCallbackScope&) = delete;
    ActiveAhudCallbackScope& operator=(const ActiveAhudCallbackScope&) = delete;

    ~ActiveAhudCallbackScope() {
        g_active_ahud_subscription_state.Set(previous_subscription_);
        g_active_ahud_callback_state.Set(previous_state_);
    }

private:
    const void* previous_state_{};
    const void* previous_subscription_{};
};

class AddressWaitApi final {
public:
    using WaitOnAddressFunction = BOOL(WINAPI*)(
        volatile VOID*, PVOID, SIZE_T, DWORD);
    using WakeByAddressAllFunction = VOID(WINAPI*)(PVOID);

    [[nodiscard]] static const AddressWaitApi& Instance() noexcept {
        static const AddressWaitApi api;
        return api;
    }

    [[nodiscard]] WaitOnAddressFunction Wait() const noexcept {
        return wait_;
    }

    [[nodiscard]] WakeByAddressAllFunction WakeAll() const noexcept {
        return wake_all_;
    }

private:
    AddressWaitApi() noexcept {
        HMODULE module = GetModuleHandleW(L"kernelbase.dll");
        if (module == nullptr) module = GetModuleHandleW(L"kernel32.dll");
        if (module == nullptr) return;
        wait_ = reinterpret_cast<WaitOnAddressFunction>(
            GetProcAddress(module, "WaitOnAddress"));
        wake_all_ = reinterpret_cast<WakeByAddressAllFunction>(
            GetProcAddress(module, "WakeByAddressAll"));
    }

    WaitOnAddressFunction wait_{};
    WakeByAddressAllFunction wake_all_{};
};

class AdmissionGate final {
public:
    [[nodiscard]] bool TryEnter() noexcept {
        std::uint64_t observed = Load();
        for (;;) {
            if ((observed & kClosedBit) != 0 ||
                (observed & kActiveMask) == kActiveMask) {
                return false;
            }
            const std::uint64_t desired = observed + 1U;
            const auto previous = static_cast<std::uint64_t>(InterlockedCompareExchange64(
                &value_, static_cast<LONG64>(desired), static_cast<LONG64>(observed)));
            if (previous == observed) return true;
            observed = previous;
        }
    }

    void Close() noexcept {
        static_cast<void>(InterlockedOr64(&value_, static_cast<LONG64>(kClosedBit)));
        WakeAll(&value_);
    }

    void Leave() noexcept {
        const auto remaining =
            static_cast<std::uint64_t>(InterlockedDecrement64(&value_)) & kActiveMask;
        if (remaining == 0) {
            WakeAll(&value_);
        }
    }

    [[nodiscard]] bool IsDrained() const noexcept {
        return (Load() & kActiveMask) == 0;
    }

    [[nodiscard]] bool DrainUntil(
        std::chrono::steady_clock::time_point deadline) noexcept {
        for (;;) {
            const std::uint64_t observed = Load();
            if ((observed & kActiveMask) == 0) return true;
            if (deadline != std::chrono::steady_clock::time_point::max() &&
                std::chrono::steady_clock::now() >= deadline) {
                return false;
            }

            const DWORD timeout = RemainingMilliseconds(deadline);
            LONG64 expected = static_cast<LONG64>(observed);
            Wait(&value_, expected, timeout);
        }
    }

private:
    static void Wait(volatile LONG64* address, LONG64 expected, DWORD timeout) noexcept {
        if (const auto wait = AddressWaitApi::Instance().Wait()) {
            static_cast<void>(wait(address, &expected, sizeof(expected), timeout));
            return;
        }
        if (timeout != 0) {
            Sleep(timeout == INFINITE
                ? static_cast<DWORD>(1)
                : (std::min)(timeout, static_cast<DWORD>(1)));
        }
    }

    static void WakeAll(volatile LONG64* address) noexcept {
        if (const auto wake = AddressWaitApi::Instance().WakeAll()) {
            wake(const_cast<void*>(static_cast<const volatile void*>(address)));
        }
    }

    [[nodiscard]] std::uint64_t Load() const noexcept {
        return static_cast<std::uint64_t>(InterlockedCompareExchange64(
            const_cast<volatile LONG64*>(&value_), 0, 0));
    }

    [[nodiscard]] static DWORD RemainingMilliseconds(
        std::chrono::steady_clock::time_point deadline) noexcept {
        if (deadline == std::chrono::steady_clock::time_point::max()) {
            return INFINITE;
        }
        const auto remaining = deadline - std::chrono::steady_clock::now();
        auto milliseconds = std::chrono::duration_cast<std::chrono::milliseconds>(remaining);
        if (std::chrono::duration_cast<std::chrono::steady_clock::duration>(milliseconds) <
            remaining) {
            ++milliseconds;
        }
        if (milliseconds <= std::chrono::milliseconds::zero()) return 0;
        return static_cast<DWORD>((std::min)(
            milliseconds.count(), static_cast<std::int64_t>(INFINITE - 1U)));
    }

    static constexpr std::uint64_t kClosedBit = std::uint64_t{1} << 63U;
    static constexpr std::uint64_t kActiveMask = ~kClosedBit;
    volatile LONG64 value_{};
};

class RetiredTickCallbackQueue final {
public:
    RetiredTickCallbackQueue() {
        std::thread([this] { Run(); }).detach();
    }

    void Retire(const Ue5Adapter::TickCallback* callback) noexcept {
        if (callback == nullptr) return;
        try {
            {
                std::scoped_lock lock(mutex_);
                callbacks_.push_back(callback);
            }
            ready_.notify_one();
        } catch (...) {
            // A callback target can own arbitrary code. Preserve it rather
            // than running that destructor on a bounded lifecycle path.
        }
    }

private:
    void Run() noexcept {
        for (;;) {
            const Ue5Adapter::TickCallback* callback{};
            {
                std::unique_lock lock(mutex_);
                ready_.wait(lock, [this] { return !callbacks_.empty(); });
                callback = callbacks_.front();
                callbacks_.pop_front();
            }
            delete callback;
        }
    }

    std::mutex mutex_;
    std::condition_variable ready_;
    std::deque<const Ue5Adapter::TickCallback*> callbacks_;
};

RetiredTickCallbackQueue* ProcessRetiredTickCallbacks() noexcept {
    // This queue intentionally outlives Runtime teardown: a user callback
    // destructor may block or reenter after the bounded Adapter stop path.
    static auto* queue = []() noexcept -> RetiredTickCallbackQueue* {
        try {
            return new RetiredTickCallbackQueue();
        } catch (...) {
            return nullptr;
        }
    }();
    return queue;
}

void RetireTickCallback(const Ue5Adapter::TickCallback* callback) noexcept {
    if (auto* queue = ProcessRetiredTickCallbacks()) {
        queue->Retire(callback);
    }
    // If the process queue cannot be initialized, intentionally retain the
    // callback object rather than destroying arbitrary code during Stop.
}

std::shared_ptr<const Ue5Adapter::TickCallback> MakeTickCallback(
    Ue5Adapter::TickCallback callback) {
    if (!callback) return {};
    return std::shared_ptr<const Ue5Adapter::TickCallback>(
        new Ue5Adapter::TickCallback(std::move(callback)), RetireTickCallback);
}

template <typename Mutex>
[[nodiscard]] bool LockUntil(
    std::unique_lock<Mutex>& lock,
    std::chrono::steady_clock::time_point deadline) noexcept {
    if (deadline == std::chrono::steady_clock::time_point::max()) {
        lock.lock();
        return true;
    }
    return lock.try_lock_until(deadline);
}

BacklaneStatusV1 Status(std::uint32_t code, const char* message = nullptr) noexcept {
    return {code, 0, {message, message == nullptr ? 0U : std::strlen(message)}};
}

BacklaneStatusV1 CopyString(
    std::string_view value,
    char* destination,
    std::size_t* inout_size) noexcept {
    if (inout_size == nullptr) return Status(BACKLANE_STATUS_V1_INVALID_ARGUMENT);
    const std::size_t required = value.size() + 1;
    if (destination == nullptr || *inout_size < required) {
        *inout_size = required;
        return destination == nullptr
            ? Status(BACKLANE_STATUS_V1_OK)
            : Status(BACKLANE_STATUS_V1_BUFFER_TOO_SMALL, "destination is too small");
    }
    std::memcpy(destination, value.data(), value.size());
    destination[value.size()] = '\0';
    *inout_size = required;
    return Status(BACKLANE_STATUS_V1_OK);
}

std::int64_t Layout(
    const BuildProfile& profile,
    std::string_view key,
    std::int64_t fallback = -1) noexcept {
    const auto found = profile.layout.find(key);
    return found == profile.layout.end() ? fallback : found->second;
}

template <typename T>
bool ReadValue(const SymbolMemory& memory, std::uintptr_t address, T& value) noexcept {
    return address != 0 && memory.Read(address, &value, sizeof(value));
}

bool AddAddress(std::uintptr_t base, std::int64_t offset, std::uintptr_t& result) noexcept {
    if (base == 0 || offset < 0 ||
        static_cast<std::uint64_t>(offset) >
            (std::numeric_limits<std::uintptr_t>::max)() - base) return false;
    result = base + static_cast<std::uintptr_t>(offset);
    return true;
}

[[nodiscard]] bool ReadableRange(
    const SymbolMemory& memory,
    const std::uintptr_t address,
    const std::size_t size) noexcept {
    if (address < 0x10000U || size == 0 ||
        size > (std::numeric_limits<std::uintptr_t>::max)() - address) {
        return false;
    }
    const auto region = memory.Query(address);
    if (!region || region->state != MEM_COMMIT ||
        (region->protection & PAGE_GUARD) != 0 ||
        (region->protection & 0xFFU) == PAGE_NOACCESS) {
        return false;
    }
    const auto region_end = region->base > (std::numeric_limits<std::uintptr_t>::max)() -
            region->size
        ? (std::numeric_limits<std::uintptr_t>::max)()
        : region->base + region->size;
    return address >= region->base && size <= region_end - address;
}

[[nodiscard]] bool InvokeProcessEventGuarded(
    const Ue5Adapter::ProcessEventInvoker& invoker,
    const std::uintptr_t receiver,
    const std::uintptr_t function,
    void* const parameters,
    const std::size_t parameter_size,
    std::uint32_t* const fault_code = nullptr) noexcept {
    // Both arguments are UObject addresses, not executable entry points. Neither
    // requires a 4 GiB floor; retain only Windows' inaccessible low-address range.
    if (!invoker || receiver < 0x10000ULL || function < 0x10000ULL) {
        return false;
    }
#if defined(_MSC_VER)
    __try {
        return invoker(receiver, function, parameters, parameter_size);
    } __except ((fault_code != nullptr ? *fault_code = GetExceptionCode() : 0),
                EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
#else
    try {
        return invoker(receiver, function, parameters, parameter_size);
    } catch (...) {
        return false;
    }
#endif
}

bool AddLayoutOffset(
    std::int64_t offset,
    std::int64_t additional,
    std::int64_t& result) noexcept {
    if (offset < 0 || additional < 0 ||
        offset > (std::numeric_limits<std::int64_t>::max)() - additional) {
        return false;
    }
    result = offset + additional;
    return true;
}

bool ReadPointerAt(
    const SymbolMemory& memory,
    std::uintptr_t base,
    std::int64_t offset,
    std::uintptr_t& result) noexcept {
    std::uintptr_t address{};
    return AddAddress(base, offset, address) && ReadValue(memory, address, result) && result != 0;
}

bool ReadNullablePointerAt(
    const SymbolMemory& memory,
    std::uintptr_t base,
    std::int64_t offset,
    std::uintptr_t& result) noexcept {
    std::uintptr_t address{};
    return AddAddress(base, offset, address) && ReadValue(memory, address, result);
}

bool AddUnsignedAddress(
    std::uintptr_t base,
    std::uint64_t offset,
    std::uintptr_t& result) noexcept {
    if (base == 0 || offset > (std::numeric_limits<std::uintptr_t>::max)() - base) {
        return false;
    }
    result = base + static_cast<std::uintptr_t>(offset);
    return true;
}

struct ObjectRegistryState {
    std::uintptr_t items{};
    std::uint32_t count{};
    std::uint32_t max_count{};
    std::uint32_t max_chunks{};
    std::uint32_t num_chunks{};
    std::uint32_t chunk_size{};
    std::uint32_t item_stride{};
    std::uint32_t object_offset{};
    std::uint32_t serial_offset{};
    std::uint64_t chunk_signature{};
};

bool ReadObjectChunk(
    const SymbolMemory& memory,
    const ObjectRegistryState& registry,
    std::uint32_t page,
    std::uintptr_t& chunk) noexcept {
    if (registry.items == 0 || page >= registry.num_chunks ||
        page > (std::numeric_limits<std::uint64_t>::max)() / sizeof(std::uintptr_t)) {
        return false;
    }
    std::uintptr_t entry{};
    return AddUnsignedAddress(
               registry.items,
               static_cast<std::uint64_t>(page) * sizeof(std::uintptr_t), entry) &&
        ReadValue(memory, entry, chunk) && chunk != 0 &&
        (chunk & (alignof(std::uintptr_t) - 1U)) == 0;
}

bool ReadObjectSlot(
    const SymbolMemory& memory,
    const ObjectRegistryState& registry,
    std::uint32_t index,
    std::uintptr_t& object,
    std::uint32_t& serial) noexcept {
    if (registry.items == 0 || registry.chunk_size == 0 || registry.item_stride == 0 ||
        index >= registry.count || registry.count > registry.max_count ||
        registry.num_chunks > registry.max_chunks) {
        return false;
    }
    const std::uint32_t page = index / registry.chunk_size;
    const std::uint32_t slot = index % registry.chunk_size;
    std::uintptr_t chunk{};
    if (!ReadObjectChunk(memory, registry, page, chunk) ||
        slot > (std::numeric_limits<std::uint64_t>::max)() / registry.item_stride) {
        return false;
    }
    std::uintptr_t item{};
    std::uintptr_t object_address{};
    std::uintptr_t serial_address{};
    return AddUnsignedAddress(
               chunk, static_cast<std::uint64_t>(slot) * registry.item_stride, item) &&
        AddUnsignedAddress(item, registry.object_offset, object_address) &&
        AddUnsignedAddress(item, registry.serial_offset, serial_address) &&
        ReadValue(memory, object_address, object) && ReadValue(memory, serial_address, serial);
}

bool ReadObjectChunkSignature(
    const SymbolMemory& memory,
    const ObjectRegistryState& registry,
    const std::uint32_t object_count,
    std::uint64_t& signature) noexcept {
    const std::uint64_t required_chunks = object_count == 0 ? 0 :
        (static_cast<std::uint64_t>(object_count) + registry.chunk_size - 1U) /
            registry.chunk_size;
    constexpr std::uint64_t kFnvOffset = 1469598103934665603ULL;
    constexpr std::uint64_t kFnvPrime = 1099511628211ULL;
    signature = kFnvOffset;
    for (std::uint32_t page = 0; page < required_chunks; ++page) {
        std::uintptr_t chunk{};
        if (!ReadObjectChunk(memory, registry, page, chunk)) return false;
        signature ^= static_cast<std::uint64_t>(chunk);
        signature *= kFnvPrime;
    }
    return true;
}

bool LoadObjectRegistry(
    const BuildProfile& profile,
    const SymbolMemory& memory,
    std::uintptr_t address,
    ObjectRegistryState& registry) noexcept {
    const auto items_offset = Layout(profile, "objects.itemsOffset");
    const auto count_offset = Layout(profile, "objects.countOffset");
    const auto max_count_offset = Layout(profile, "objects.maxCountOffset");
    const auto max_chunks_offset = Layout(profile, "objects.maxChunksOffset");
    const auto num_chunks_offset = Layout(profile, "objects.numChunksOffset");
    const auto chunk_count_size = Layout(
        profile, "objects.chunkCountSize", sizeof(std::uint32_t));
    const auto chunk_size = Layout(profile, "objects.chunkSize");
    const auto item_stride = Layout(profile, "objects.itemStride");
    const auto object_offset = Layout(profile, "objects.objectOffset");
    const auto serial_offset = Layout(profile, "objects.serialOffset");
    constexpr std::int64_t kMaximumHeaderOffset = 4096;
    constexpr std::int64_t kMaximumObjects = 16LL * 1024LL * 1024LL;
    constexpr std::int64_t kMaximumChunks = 4096;
    if (items_offset < 0 || count_offset < 0 || max_count_offset < 0 ||
        max_chunks_offset < 0 || num_chunks_offset < 0 ||
        items_offset > kMaximumHeaderOffset || count_offset > kMaximumHeaderOffset ||
        max_count_offset > kMaximumHeaderOffset ||
        max_chunks_offset > kMaximumHeaderOffset ||
        num_chunks_offset > kMaximumHeaderOffset ||
        (chunk_count_size != static_cast<std::int64_t>(sizeof(std::uint16_t)) &&
         chunk_count_size != static_cast<std::int64_t>(sizeof(std::uint32_t))) ||
        chunk_size <= 0 ||
        chunk_size > kMaximumObjects ||
        (chunk_size & (chunk_size - 1)) != 0 || item_stride <
            static_cast<std::int64_t>(sizeof(std::uintptr_t)) || item_stride > 4096 ||
        object_offset < 0 || object_offset > item_stride -
            static_cast<std::int64_t>(sizeof(std::uintptr_t)) || serial_offset < 0 ||
        serial_offset > item_stride - static_cast<std::int64_t>(sizeof(std::uint32_t))) {
        return false;
    }

    ObjectRegistryState next;
    next.chunk_size = static_cast<std::uint32_t>(chunk_size);
    next.item_stride = static_cast<std::uint32_t>(item_stride);
    next.object_offset = static_cast<std::uint32_t>(object_offset);
    next.serial_offset = static_cast<std::uint32_t>(serial_offset);
    std::uintptr_t count_address{};
    std::uintptr_t max_count_address{};
    std::uintptr_t max_chunks_address{};
    std::uintptr_t num_chunks_address{};
    const auto read_chunk_count = [&](std::uintptr_t field, std::uint32_t& value) {
        if (chunk_count_size == static_cast<std::int64_t>(sizeof(std::uint16_t))) {
            std::uint16_t packed{};
            if (!ReadValue(memory, field, packed)) return false;
            value = packed;
            return true;
        }
        return ReadValue(memory, field, value);
    };
    if (!ReadPointerAt(memory, address, items_offset, next.items) ||
        !AddAddress(address, count_offset, count_address) ||
        !AddAddress(address, max_count_offset, max_count_address) ||
        !AddAddress(address, max_chunks_offset, max_chunks_address) ||
        !AddAddress(address, num_chunks_offset, num_chunks_address) ||
        !ReadValue(memory, count_address, next.count) ||
        !ReadValue(memory, max_count_address, next.max_count) ||
        !read_chunk_count(max_chunks_address, next.max_chunks) ||
        !read_chunk_count(num_chunks_address, next.num_chunks) || next.max_count == 0 ||
        next.max_count > kMaximumObjects || next.count > next.max_count ||
        next.max_chunks == 0 || next.max_chunks > kMaximumChunks ||
        next.num_chunks > next.max_chunks ||
        static_cast<std::uint64_t>(next.max_count) >
            static_cast<std::uint64_t>(next.max_chunks) * next.chunk_size) {
        return false;
    }
    const std::uint64_t required_chunks = next.count == 0 ? 0 :
        (static_cast<std::uint64_t>(next.count) + next.chunk_size - 1U) / next.chunk_size;
    if (required_chunks > next.num_chunks) return false;

    if (!ReadObjectChunkSignature(memory, next, next.count, next.chunk_signature)) return false;
    if (next.count != 0) {
        std::uintptr_t ignored_object{};
        std::uint32_t ignored_serial{};
        if (!ReadObjectSlot(memory, next, 0, ignored_object, ignored_serial) ||
            !ReadObjectSlot(
                memory, next, next.count - 1U, ignored_object, ignored_serial)) {
            return false;
        }
    }
    registry = next;
    return true;
}

std::uint64_t EncodeObjectHandle(std::uint32_t index, std::uint32_t serial) noexcept {
    return (static_cast<std::uint64_t>(serial) << 32U) |
        (static_cast<std::uint64_t>(index) + 1U);
}

bool DecodeExactObjectPath(
    const BacklaneStringViewV1 path,
    std::wstring& decoded) {
    constexpr std::size_t kMaximumPathBytes = 16U * 1024U;
    decoded.clear();
    if (path.data == nullptr || path.size == 0 || path.size > kMaximumPathBytes ||
        path.size > static_cast<std::size_t>((std::numeric_limits<int>::max)()) ||
        std::memchr(path.data, '\0', path.size) != nullptr) {
        return false;
    }
    const int source_size = static_cast<int>(path.size);
    const int count = MultiByteToWideChar(
        CP_UTF8, MB_ERR_INVALID_CHARS, path.data, source_size, nullptr, 0);
    if (count <= 0) return false;
    decoded.resize(static_cast<std::size_t>(count));
    return MultiByteToWideChar(
               CP_UTF8,
               MB_ERR_INVALID_CHARS,
               path.data,
               source_size,
               decoded.data(),
               count) == count;
}


}  // namespace

struct Ue5Adapter::State {
struct SemanticServiceEndpoint;
struct CallbackEndpoint;
struct AhudServiceEndpoint;
struct ProcessEventServiceEndpoint;
BuildFingerprint fingerprint;
BuildProfile profile;
ProfileResolutionSnapshot resolution;
std::atomic<std::uint64_t> resolution_revision{1};
std::shared_ptr<const SymbolMemory> memory;
FeatureLayoutValidatorRegistry feature_layout_validators;
AdapterServiceRegistry* services{};
Ue5Adapter::ProcessEventInvoker process_event_invoker;
Ue5Adapter::ObjectLookup object_lookup;
mutable std::timed_mutex mutex;
std::timed_mutex lifecycle_mutex;
mutable std::recursive_timed_mutex publication_mutex;
std::atomic<std::shared_ptr<const TickCallback>> configured_tick_callback;
std::atomic_bool started{};
std::atomic_bool stopping{};
std::atomic<std::uint64_t> lifecycle_epoch{};
std::atomic<DWORD> game_thread_id{};
std::atomic<std::uint64_t> tick_sequence{};
std::atomic<std::uint64_t> rejected_thread_ticks{};
std::uintptr_t world_pointer{};
std::uint64_t world_generation{};
std::uint64_t world_change_sequence{};
std::uint32_t world_name_id{};
bool world_name_layout_available{};
bool world_name_readable{};
ObjectRegistryState object_registry{};
std::uint64_t object_generation{};
struct ReflectedBoolParameter {
        std::uint16_t byte_offset{};
        std::uint8_t field_mask{};
        std::uint8_t byte_mask{};
    };
mutable std::atomic<std::uint64_t> reflection_fault_count{};
mutable std::atomic<std::uintptr_t> last_reflection_fault_function{};
mutable std::atomic<std::uint32_t> last_reflection_fault_code{};
mutable std::uint64_t string_table_binding_attempts{};
mutable std::uint64_t string_table_binding_failures{};
mutable std::uint64_t string_table_call_count{};
mutable std::uint64_t string_table_success_count{};
mutable std::uint64_t string_table_thread_rejections{};
mutable std::uint8_t string_table_binding_failure_code{};
mutable std::string string_table_last_key;
mutable std::string string_table_last_value;
struct SparseMapView {
        std::uintptr_t map{};
        std::uintptr_t data{};
        std::uintptr_t flags_data{};
        std::int32_t num{};
        std::int32_t num_free{};
        std::int32_t max{};
        std::int32_t flags_num{};
        std::int32_t flags_max{};
        std::int64_t stride{};
        std::int64_t row_offset{};
        std::vector<std::uint32_t> flags;
    };
struct StringTableEntryBinding {
        std::uintptr_t function{};
        std::uintptr_t receiver{};
        std::uint64_t table_id{};
        std::uint16_t parms_size{};
        std::uint16_t table_offset{};
        std::uint16_t key_offset{};
        std::uint16_t return_offset{};
        std::uint64_t object_generation{};
        bool attempted{};
        std::array<std::uint8_t, 64> parameters{};
    };
mutable StringTableEntryBinding string_table_entry;
struct RegisteredStringTablesBinding {
        std::uintptr_t function{};
        std::uintptr_t receiver{};
        std::uint16_t parms_size{};
        std::uint16_t return_offset{};
        std::uint64_t object_generation{};
        bool attempted{};
        std::array<std::uint8_t, 64> parameters{};
    };
mutable RegisteredStringTablesBinding registered_string_tables;
enum class AhudFunctionKind : std::size_t {
        ReceiveDrawHud,
        Project,
        DrawText,
        DrawLine,
        DrawRect,
        GetTextSize,
        Count,
    };
static constexpr std::size_t kAhudFunctionCount =
        static_cast<std::size_t>(AhudFunctionKind::Count);
static constexpr std::size_t kMaximumAhudParameters = 7;
struct AhudFunctionBinding {
        std::uintptr_t function{};
        std::uint16_t parms_size{};
        std::array<std::uint16_t, kMaximumAhudParameters> offsets{};
        std::array<ReflectedBoolParameter, kMaximumAhudParameters> bool_parameters{};
    };
struct AhudBinding {
        std::array<AhudFunctionBinding, kAhudFunctionCount> functions{};
        std::uint64_t object_generation{};
    };
struct AhudDiscovery {
        std::array<std::optional<AhudFunctionBinding>, kAhudFunctionCount> functions{};
        std::uint64_t object_generation{};
        std::uint32_t next_object_index{};
        bool discovery_complete{};
    } ahud_discovery;
struct AhudParameterSpec {
        std::string_view name;
        std::string_view type;
        std::string_view structure;
        std::int32_t element_size{};
        bool return_value{};
    };
struct AhudFunctionSpec {
        AhudFunctionKind kind{};
        std::string_view name;
        std::uint16_t parms_size{};
        std::span<const AhudParameterSpec> parameters;
    };
struct AhudFrameCallContext {
        std::uintptr_t hud{};
        const AhudBinding* binding{};
        const ProcessEventInvoker* invoker{};
        std::atomic_uint64_t* process_event_call_count{};
    };
struct NativeUtf16StringHeader {
        wchar_t* data{};
        std::int32_t count{};
        std::int32_t capacity{};
    };
std::atomic<std::shared_ptr<const AhudBinding>> ahud_binding;
std::atomic_bool ahud_demand{};
std::atomic_uint64_t ahud_frame_count{};
std::atomic_uint64_t ahud_process_event_call_count{};
std::unique_ptr<Ue5StreamingSourceOverride> streaming_source_override;
mutable std::unordered_map<std::uint32_t, std::string> name_snapshot_cache;
bool framework_hook_ready{};
bool ahud_hook_ready{};
bool process_event_hook_ready{};
std::uint64_t deferred_resolution_retry_sequence{1};
std::vector<std::pair<std::string, const void*>> published;
std::vector<std::pair<std::string, const void*>> pending_revocations;
std::optional<std::pair<std::string, const void*>> revocation_in_flight;
std::atomic_bool revocation_call_active{};
std::atomic<std::shared_ptr<SemanticServiceEndpoint>> semantic_endpoint;
std::shared_ptr<SemanticServiceEndpoint> draining_semantic_endpoint;
std::atomic<std::shared_ptr<CallbackEndpoint>> callback_endpoint;
std::shared_ptr<CallbackEndpoint> draining_callback_endpoint;
std::atomic<std::shared_ptr<AhudServiceEndpoint>> ahud_endpoint;
std::shared_ptr<AhudServiceEndpoint> draining_ahud_endpoint;
std::atomic<std::shared_ptr<ProcessEventServiceEndpoint>> process_event_endpoint;
std::shared_ptr<ProcessEventServiceEndpoint> draining_process_event_endpoint;
void DispatchAhudFrame(
        std::uintptr_t object,
        std::uintptr_t function,
        void* parameters,
        const ProcessEventInvoker& process_event) noexcept;
struct StreamingCompletionBinding {
        std::uintptr_t subsystem{};
        std::uintptr_t function{};
        std::uint16_t parms_size{};
        std::uint16_t return_value_offset{};
        bool available{};
        bool resolved{};
    } streaming_completion_binding;

const ResolvedSymbol* Symbol(std::string_view id) const noexcept {
        return resolution.FindSymbol(id);
    }

[[nodiscard]] static constexpr std::size_t AhudIndex(
        const AhudFunctionKind kind) noexcept {
        return static_cast<std::size_t>(kind);
    }

[[nodiscard]] static AhudFunctionSpec AhudSpec(
        const AhudFunctionKind kind) noexcept {
        static constexpr std::array receive{
            AhudParameterSpec{"SizeX", "IntProperty", {}, 4, false},
            AhudParameterSpec{"SizeY", "IntProperty", {}, 4, false},
        };
        static constexpr std::array project{
            AhudParameterSpec{"Location", "StructProperty", "Vector", 24, false},
            AhudParameterSpec{"bClampToZeroPlane", "BoolProperty", {}, 1, false},
            AhudParameterSpec{"ReturnValue", "StructProperty", "Vector", 24, true},
        };
        static constexpr std::array draw_text{
            AhudParameterSpec{"Text", "StrProperty", {}, 16, false},
            AhudParameterSpec{"TextColor", "StructProperty", "LinearColor", 16, false},
            AhudParameterSpec{"ScreenX", "FloatProperty", {}, 4, false},
            AhudParameterSpec{"ScreenY", "FloatProperty", {}, 4, false},
            AhudParameterSpec{"Font", "ObjectProperty", {}, 8, false},
            AhudParameterSpec{"Scale", "FloatProperty", {}, 4, false},
            AhudParameterSpec{"bScalePosition", "BoolProperty", {}, 1, false},
        };
        static constexpr std::array draw_line{
            AhudParameterSpec{"StartScreenX", "FloatProperty", {}, 4, false},
            AhudParameterSpec{"StartScreenY", "FloatProperty", {}, 4, false},
            AhudParameterSpec{"EndScreenX", "FloatProperty", {}, 4, false},
            AhudParameterSpec{"EndScreenY", "FloatProperty", {}, 4, false},
            AhudParameterSpec{"LineColor", "StructProperty", "LinearColor", 16, false},
            AhudParameterSpec{"LineThickness", "FloatProperty", {}, 4, false},
        };
        static constexpr std::array draw_rect{
            AhudParameterSpec{"RectColor", "StructProperty", "LinearColor", 16, false},
            AhudParameterSpec{"ScreenX", "FloatProperty", {}, 4, false},
            AhudParameterSpec{"ScreenY", "FloatProperty", {}, 4, false},
            AhudParameterSpec{"ScreenW", "FloatProperty", {}, 4, false},
            AhudParameterSpec{"ScreenH", "FloatProperty", {}, 4, false},
        };
        static constexpr std::array get_text_size{
            AhudParameterSpec{"Text", "StrProperty", {}, 16, false},
            AhudParameterSpec{"OutWidth", "FloatProperty", {}, 4, false},
            AhudParameterSpec{"OutHeight", "FloatProperty", {}, 4, false},
            AhudParameterSpec{"Font", "ObjectProperty", {}, 8, false},
            AhudParameterSpec{"Scale", "FloatProperty", {}, 4, false},
        };
        switch (kind) {
        case AhudFunctionKind::ReceiveDrawHud:
            return {kind, "ReceiveDrawHUD", 8, receive};
        case AhudFunctionKind::Project:
            return {kind, "Project", 56, project};
        case AhudFunctionKind::DrawText:
            return {kind, "DrawText", 53, draw_text};
        case AhudFunctionKind::DrawLine:
            return {kind, "DrawLine", 36, draw_line};
        case AhudFunctionKind::DrawRect:
            return {kind, "DrawRect", 32, draw_rect};
        case AhudFunctionKind::GetTextSize:
            return {kind, "GetTextSize", 36, get_text_size};
        case AhudFunctionKind::Count: break;
        }
        return {};
    }

bool Publish(
        std::string id,
        std::uint32_t version,
        const void* table,
        AdapterServiceRegistry::QueryObserver query_observer = {},
        std::shared_ptr<const void> lifetime = {}) {
        std::scoped_lock publication_lock(publication_mutex);
        if (stopping.load(std::memory_order_acquire)) return false;
        if (!services->Publish(
                id, version, table, std::move(query_observer), std::move(lifetime))) {
            return false;
        }
        published.emplace_back(std::move(id), table);
        return true;
    }

bool IsPublished(std::string_view id) const noexcept {
        std::scoped_lock publication_lock(publication_mutex);
        return std::ranges::any_of(published, [&](const auto& entry) {
            return entry.first == id;
        });
    }

bool PublishIfMissing(
        std::string_view id,
        std::uint32_t version,
        const void* table,
        AdapterServiceRegistry::QueryObserver query_observer = {},
        std::shared_ptr<const void> lifetime = {}) {
        return IsPublished(id) || Publish(
            std::string(id), version, table, std::move(query_observer), std::move(lifetime));
    }

[[nodiscard]] std::size_t PublishedCount() const noexcept {
        std::scoped_lock publication_lock(publication_mutex);
        return published.size();
    }

[[nodiscard]] bool SemanticServicesAvailable() const noexcept {
        return resolution.state != ProfileResolutionState::NoProfile &&
            resolution.profile_hash == profile.source_hash;
    }

[[nodiscard]] bool SemanticServicesRunning() const noexcept {
        return started.load(std::memory_order_acquire);
    }

[[nodiscard]] bool SemanticFeatureRunning(std::string_view feature) const noexcept {
        return SemanticServicesRunning() && SemanticFeatureAvailable(feature);
    }

[[nodiscard]] static bool LayoutKeysAvailable(
        const BuildProfile& profile,
        std::initializer_list<std::string_view> keys) noexcept {
        constexpr std::int64_t kMaximumFieldOffset = 64LL * 1024LL * 1024LL;
        return std::ranges::all_of(keys, [&profile](const std::string_view key) {
            const auto value = Layout(profile, key);
            return value >= 0 && value <= kMaximumFieldOffset;
        });
    }

[[nodiscard]] static bool FeatureDeclaresLayoutValidator(
        const BuildProfile& profile,
        std::string_view feature,
        std::string_view validator) noexcept {
        const auto validators = profile.feature_layout_validators.find(feature);
        return validators != profile.feature_layout_validators.end() && std::ranges::any_of(
            validators->second, [validator](const std::string& candidate) {
                return candidate == validator;
            });
    }

[[nodiscard]] static bool FeatureDeclaresSymbol(
        const BuildProfile& profile,
        std::string_view feature,
        std::string_view symbol) noexcept {
        const auto symbols = profile.features.find(feature);
        return symbols != profile.features.end() && std::ranges::any_of(
            symbols->second, [symbol](const std::string& candidate) {
                return candidate == symbol;
            });
    }

[[nodiscard]] static bool FeatureDeclaresDependency(
        const BuildProfile& profile,
        std::string_view feature,
        std::string_view dependency) noexcept {
        const auto dependencies = profile.feature_dependencies.find(feature);
        return dependencies != profile.feature_dependencies.end() && std::ranges::any_of(
            dependencies->second, [dependency](const std::string& candidate) {
                return candidate == dependency;
            });
    }

[[nodiscard]] bool Ue5StreamingSourceAvailable() const noexcept {
        return resolution.FeatureAvailable("ue5.streaming-source") &&
            LayoutKeysAvailable(profile, {
                "world.gameInstance",
                "gameInstance.localPlayers",
                "localPlayer.controller",
                "controller.streamingSourceVtableOffset"}) &&
            FeatureDeclaresLayoutValidator(
                profile, "ue5.streaming-source", "ue5-streaming-source-layout-v1");
    }

[[nodiscard]] bool ObjectFindAvailable() const noexcept {
        return static_cast<bool>(object_lookup) &&
            resolution.FeatureAvailable(kUe5ObjectFindFeature) &&
            resolution.FeatureAvailable("ue5.objects") &&
            FeatureDeclaresSymbol(
                profile, kUe5ObjectFindFeature, kUe5StaticFindObjectSymbol) &&
            FeatureDeclaresDependency(
                profile, kUe5ObjectFindFeature, "ue5.objects") &&
            FeatureDeclaresLayoutValidator(
                profile,
                kUe5ObjectFindFeature,
                kUe5StaticFindObjectAbiValidator);
    }

[[nodiscard]] bool AhudFeatureAvailable() const noexcept {
        return framework_hook_ready && ahud_hook_ready &&
            resolution.FeatureAvailable("ue5.ahud") &&
            resolution.FeatureAvailable("ue5.functions") &&
            resolution.FeatureAvailable(kUe5ProcessEventFeature) &&
            LayoutKeysAvailable(profile, {
                "object.class",
                "object.nameOffset",
                "object.outer",
                "ustruct.propertyLink",
                "ufunction.numParms",
                "ufunction.parmsSize",
                "ufunction.returnValueOffset",
                "ffield.class",
                "ffield.name",
                "ffieldClass.name",
                "fproperty.arrayDim",
                "fproperty.elementSize",
                "fproperty.offsetInternal",
                "fproperty.propertyLinkNext",
                "fstructProperty.struct",
                "fboolProperty.fieldSize",
                "fboolProperty.byteOffset",
                "fboolProperty.byteMask",
                "fboolProperty.fieldMask"}) &&
            FeatureDeclaresDependency(profile, "ue5.ahud", "ue5.functions") &&
            FeatureDeclaresDependency(
                profile, "ue5.ahud", kUe5ProcessEventFeature) &&
            FeatureDeclaresLayoutValidator(
                profile, "ue5.ahud", "ue5-ahud-reflection-v1");
    }

[[nodiscard]] bool SemanticFeatureAvailable(std::string_view feature) const noexcept {
        if (!SemanticServicesAvailable() || !resolution.FeatureAvailable(feature)) return false;
        return feature == "ue5.streaming-source" && Ue5StreamingSourceAvailable();
    }

bool PublishAvailableServices(const std::weak_ptr<State>& self);

void RevokePublishedFrom(std::size_t first) noexcept {
        static_cast<void>(RevokePublishedFromUntil(
            first, std::chrono::steady_clock::time_point::max()));
    }

[[nodiscard]] bool RevokePublishedFromUntil(
        std::size_t first,
        std::chrono::steady_clock::time_point deadline) noexcept {
        {
            std::unique_lock publication_lock(publication_mutex, std::defer_lock);
            if (!LockUntil(publication_lock, deadline)) return false;
            const std::size_t begin = (std::min)(first, published.size());
            try {
                pending_revocations.reserve(
                    pending_revocations.size() + published.size() - begin);
            } catch (...) {
                return false;
            }
            for (std::size_t index = begin; index < published.size(); ++index) {
                pending_revocations.emplace_back(std::move(published[index]));
            }
            published.resize(begin);
        }
        return RevokePendingUntil(deadline);
    }

[[nodiscard]] bool RevokePendingUntil(
        std::chrono::steady_clock::time_point deadline) noexcept {
        for (;;) {
            std::string_view id;
            const void* table{};
            {
                std::unique_lock publication_lock(publication_mutex, std::defer_lock);
                if (!LockUntil(publication_lock, deadline)) return false;
                // The in-flight entry owns the string behind id. Exactly one
                // revoker may borrow it until that owner has finalized the
                // registry call, otherwise another Stop could move it away.
                if (revocation_call_active.load(std::memory_order_acquire)) return false;
                if (!revocation_in_flight) {
                    if (pending_revocations.empty()) return true;
                    revocation_in_flight.emplace(std::move(pending_revocations.back()));
                    pending_revocations.pop_back();
                }
                revocation_call_active.store(true, std::memory_order_release);
                id = revocation_in_flight->first;
                table = revocation_in_flight->second;
            }

            const auto result = services->RevokeUntil(id, table, deadline);
            std::optional<std::pair<std::string, const void*>> completed;
            {
                std::unique_lock publication_lock(publication_mutex, std::defer_lock);
                if (!LockUntil(publication_lock, deadline)) {
                    revocation_call_active.store(false, std::memory_order_release);
                    return false;
                }
                if (result == AdapterServiceRegistry::RevokeResult::TimedOut) {
                    revocation_call_active.store(false, std::memory_order_release);
                    return false;
                }
                if (revocation_in_flight &&
                    revocation_in_flight->first == id &&
                    revocation_in_flight->second == table) {
                    completed.emplace(std::move(*revocation_in_flight));
                    revocation_in_flight.reset();
                }
                revocation_call_active.store(false, std::memory_order_release);
            }
            // The retired identifier is released after the publication lock.
        }
    }

[[nodiscard]] bool ServiceAvailableForPublication(std::string_view id) const noexcept {
        if (id == BACKLANE_UE5_BUILD_SERVICE_V1_ID) {
            return true;
        }
        if (id == BACKLANE_UE5_FRAMEWORK_SERVICE_V1_ID) {
            return framework_hook_ready && resolution.FeatureAvailable("ue5.framework");
        }
        if (id == BACKLANE_UE5_PROCESS_EVENT_SERVICE_V1_ID) {
            return framework_hook_ready && process_event_hook_ready &&
                resolution.FeatureAvailable(kUe5ProcessEventFeature) &&
                process_event_endpoint.load(std::memory_order_acquire) != nullptr;
        }
        if (id == BACKLANE_UE5_AHUD_SERVICE_V1_ID) {
            return AhudFeatureAvailable();
        }
        if (id == BACKLANE_UE5_NAMES_SERVICE_V1_ID) {
            return resolution.FeatureAvailable("ue5.names");
        }
        if (id == BACKLANE_UE5_OBJECTS_SERVICE_V1_ID) {
            return framework_hook_ready && resolution.FeatureAvailable("ue5.objects");
        }
        if (id == BACKLANE_UE5_ASSETS_SERVICE_V1_ID) {
            return framework_hook_ready && resolution.FeatureAvailable(kUe5AssetsFeature) &&
                ObjectFindAvailable() && static_cast<bool>(process_event_invoker);
        }
        if (id == BACKLANE_UE5_WORLD_SERVICE_V1_ID) {
            return framework_hook_ready && resolution.FeatureAvailable("ue5.world");
        }
        if (id == BACKLANE_UE5_STREAMING_SOURCE_SERVICE_V1_ID) {
            return framework_hook_ready && Ue5StreamingSourceAvailable();
        }

        return false;
    }

void RevokePublishedUnavailable() {
        {
            std::scoped_lock publication_lock(publication_mutex);
            const auto unavailable = std::count_if(
                published.begin(), published.end(), [this](const auto& service) {
                    return !ServiceAvailableForPublication(service.first);
                });
            pending_revocations.reserve(
                pending_revocations.size() + static_cast<std::size_t>(unavailable));
            auto service = published.begin();
            while (service != published.end()) {
                if (ServiceAvailableForPublication(service->first)) {
                    ++service;
                    continue;
                }
                pending_revocations.emplace_back(std::move(*service));
                service = published.erase(service);
            }
        }
        static_cast<void>(RevokePendingUntil(std::chrono::steady_clock::time_point::max()));
    }

void RefreshDeferredResolution(
        std::uint64_t sequence,
        const std::shared_ptr<State>& self) noexcept {
        constexpr std::uint64_t kRetryIntervalTicks = 60;
        if (!started.load(std::memory_order_acquire) || !framework_hook_ready ||
            sequence < deferred_resolution_retry_sequence) {
            return;
        }
        deferred_resolution_retry_sequence = sequence + kRetryIntervalTicks;
        try {
            ProfileResolutionSnapshot refreshed = resolution;
            SymbolResolver resolver(
                memory, {}, {}, feature_layout_validators);
            if (!resolver.RevalidateDeferredCandidates(profile, refreshed)) return;

            if (!started.load(std::memory_order_acquire)) return;
            const auto first_new_service = PublishedCount();
            const ProfileResolutionSnapshot previous = std::move(resolution);
            resolution = std::move(refreshed);

            if (!PublishAvailableServices(self)) {
                RevokePublishedFrom(first_new_service);
                resolution = previous;
            } else {
                RevokePublishedUnavailable();
                resolution_revision.fetch_add(1, std::memory_order_release);
            }
        } catch (...) {
        }
    }

std::uint32_t FeatureState(BacklaneStringViewV1 id) const noexcept {
        if (id.data == nullptr) return BACKLANE_FEATURE_V1_UNAVAILABLE;
        std::scoped_lock lock(mutex);
        const std::string_view feature(id.data, id.size);

        if (feature == "ue5.ahud") {
            return AhudFeatureAvailable()
                ? BACKLANE_FEATURE_V1_AVAILABLE
                : BACKLANE_FEATURE_V1_UNAVAILABLE;
        }

        return resolution.FeatureAvailable(feature)
            ? BACKLANE_FEATURE_V1_AVAILABLE
            : BACKLANE_FEATURE_V1_UNAVAILABLE;
    }

void InvalidateAhudBindingLocked() noexcept {
        ahud_binding.store({}, std::memory_order_release);
        ahud_discovery = {};
        ahud_discovery.object_generation = object_generation;
    }

void ResetForStartLocked() noexcept {
        asset_classes.clear();
        asset_tables.clear();
        asset_functions.clear();
        asset_preparation_active = false;




        if (world_pointer != 0) ++world_generation;
        world_pointer = 0;
        world_name_id = 0;
        world_name_layout_available = false;
        world_name_readable = false;
        if (object_registry.items != 0) ++object_generation;
        object_registry = {};

        InvalidateAhudBindingLocked();

        reflection_fault_count = 0;
        last_reflection_fault_function = 0;
        last_reflection_fault_code = 0;

        ahud_demand.store(false, std::memory_order_release);

        ahud_frame_count.store(0, std::memory_order_release);
        ahud_process_event_call_count.store(0, std::memory_order_release);
        game_thread_id.store(0, std::memory_order_release);
        tick_sequence.store(0, std::memory_order_release);
        rejected_thread_ticks.store(0, std::memory_order_release);

        deferred_resolution_retry_sequence = 1;
    }

void ClearSemanticStateForStopLocked() noexcept {

        if (world_pointer != 0) {
            world_pointer = 0;
            ++world_generation;
            ++world_change_sequence;
        }
        world_name_id = 0;
        world_name_layout_available = false;
        world_name_readable = false;

        RemoveStreamingOverride();

        framework_hook_ready = false;
        ahud_hook_ready = false;
        process_event_hook_ready = false;
        InvalidateAhudBindingLocked();

    }

void RefreshWorld(const std::uint64_t tick) noexcept {
        const auto* world_symbol = Symbol("ue5.GWorld");
        std::uintptr_t next{};
        if (world_symbol != nullptr && world_symbol->Available()) {
            static_cast<void>(ReadValue(*memory, world_symbol->address, next));
        }
        if (next != world_pointer) {

            world_pointer = next;
            ++world_generation;
            ++world_change_sequence;
        }
        world_name_id = 0;
        auto name_offset = Layout(profile, "world.nameOffset");
        if (name_offset < 0) name_offset = Layout(profile, "object.nameOffset");
        world_name_layout_available = name_offset >= 0;
        world_name_readable = false;
        std::uintptr_t address{};
        if (world_pointer != 0 && world_name_layout_available &&
            AddAddress(world_pointer, name_offset, address)) {
            world_name_readable = ReadValue(*memory, address, world_name_id);
        }
    }

void RefreshObjects() noexcept {
        const std::uint64_t previous_generation = object_generation;
        const auto* objects = Symbol("ue5.GObjects");
        ObjectRegistryState next;
        const bool available = objects != nullptr && objects->Available() &&
            LoadObjectRegistry(profile, *memory, objects->address, next);
        if (!available) {
            if (object_registry.items != 0) ++object_generation;
            object_registry = {};

            if (object_generation != previous_generation) {
                InvalidateAhudBindingLocked();


            }
            return;
        }
        bool same_chunks = next.chunk_signature == object_registry.chunk_signature;
        if (!same_chunks && object_registry.items != 0 && next.count > object_registry.count) {
            // Appending chunks does not replace existing slots. Compare the old
            // prefix so a spawn cannot invalidate its caller's object handles.
            std::uint64_t previous_chunk_signature{};
            same_chunks = ReadObjectChunkSignature(
                *memory, next, object_registry.count, previous_chunk_signature) &&
                previous_chunk_signature == object_registry.chunk_signature;
        }
        if (object_registry.items == 0 || next.items != object_registry.items ||
            next.count < object_registry.count || next.max_count != object_registry.max_count ||
            next.max_chunks != object_registry.max_chunks ||
            next.num_chunks < object_registry.num_chunks ||
            !same_chunks) {
            ++object_generation;

        }
        object_registry = next;
        if (object_generation != previous_generation) {
            InvalidateAhudBindingLocked();

        }
    }

struct PlayerLocationSample {
        std::uintptr_t controller{};
        std::uintptr_t pawn{};
        std::uintptr_t root{};
        std::uintptr_t location{};
        std::array<double, 3> position{};
    };

[[nodiscard]] bool ReadCurrentPlayerLocation(PlayerLocationSample& sample) const noexcept {
        if (!Ue5StreamingSourceAvailable() || world_pointer == 0) return false;
        std::uintptr_t game_instance{};
        std::uintptr_t players_array{};
        std::int32_t players_count{};
        std::uintptr_t local_player{};
        if (!ReadPointerAt(*memory, world_pointer, Layout(profile, "world.gameInstance"), game_instance) ||
            !ReadPointerAt(*memory, game_instance, Layout(profile, "gameInstance.localPlayers"), players_array)) {
            return false;
        }
        std::uintptr_t count_address{};
        std::int64_t local_players_count_offset{};
        if (!AddLayoutOffset(
                Layout(profile, "gameInstance.localPlayers"),
                static_cast<std::int64_t>(sizeof(std::uintptr_t)),
                local_players_count_offset) ||
            !AddAddress(game_instance, local_players_count_offset, count_address) ||
            !ReadValue(*memory, count_address, players_count) || players_count < 1 ||
            !ReadValue(*memory, players_array, local_player) || local_player == 0 ||
            !ReadPointerAt(
                *memory, local_player, Layout(profile, "localPlayer.controller"), sample.controller) ||
            !ReadPointerAt(*memory, sample.controller, Layout(profile, "controller.pawn"), sample.pawn) ||
            !ReadPointerAt(*memory, sample.pawn, Layout(profile, "actor.rootComponent"), sample.root)) {
            return false;
        }
        if (!AddAddress(sample.root, Layout(profile, "sceneComponent.location"), sample.location) ||
            !memory->Read(sample.location, sample.position.data(), sizeof(sample.position)) ||
            !std::ranges::all_of(
                sample.position, [](double value) { return std::isfinite(value); })) {
            return false;
        }
        return true;
    }

[[nodiscard]] bool InvokeNativeProcessEventLocked(
        const std::uintptr_t receiver,
        const std::uintptr_t function,
        void* const parameters,
        const std::size_t parameter_size) const noexcept {
        std::uintptr_t flags_address{};
        std::uint32_t original_flags{};
        const auto native_flag = Layout(profile, "ufunction.nativeFlag", -1);
        if (native_flag <= 0 || !process_event_invoker ||
            !AddAddress(function, Layout(profile, "ufunction.flags"), flags_address) ||
            !ReadValue(*memory, flags_address, original_flags)) {
            return false;
        }
        const auto invocation_flags = original_flags |
            static_cast<std::uint32_t>(native_flag);
        if (!memory->Write(
                flags_address, &invocation_flags, sizeof(invocation_flags))) {
            return false;
        }
        std::uint32_t exception_code{};
        const bool invoked = InvokeProcessEventGuarded(
            process_event_invoker, receiver, function, parameters, parameter_size,
            &exception_code);
        if (exception_code != 0) {
            ++reflection_fault_count;
            last_reflection_fault_function = function;
            last_reflection_fault_code = exception_code;
        }
        const bool restored = memory->Write(
            flags_address, &original_flags, sizeof(original_flags));
        return invoked && restored;
    }

[[nodiscard]] bool WeakObjectHandleLocked(
        const std::int32_t index,
        const std::int32_t serial,
        BacklaneGenerationHandleV1& handle) const noexcept {
        handle = {};
        if (index < 0 || serial <= 0 ||
            static_cast<std::uint64_t>(index) >= object_registry.count) {
            return false;
        }
        std::uintptr_t object{};
        std::uint32_t observed_serial{};
        if (!ReadObjectSlot(
                *memory, object_registry, static_cast<std::uint32_t>(index),
                object, observed_serial) || object == 0 ||
            observed_serial != static_cast<std::uint32_t>(serial)) {
            return false;
        }
        handle = {
            EncodeObjectHandle(
                static_cast<std::uint32_t>(index), observed_serial),
            object_generation};
        return true;
    }

[[nodiscard]] bool ReadWeakObjectPointerLocked(
        const std::uintptr_t address,
        std::uintptr_t& object) const noexcept {
        object = 0;
        if (address == 0) return false;
        std::int32_t index{};
        std::int32_t serial{};
        if (!ReadValue(*memory, address, index) ||
            !ReadValue(
                *memory,
                address + static_cast<std::uintptr_t>(sizeof(index)),
                serial)) {
            return false;
        }
        BacklaneGenerationHandleV1 handle{};
        if (!WeakObjectHandleLocked(index, serial, handle)) return false;
        return ResolveObjectHandleLocked(handle, object) && object != 0;
    }

[[nodiscard]] bool ReadSparseMapViewLocked(
        const std::uintptr_t map,
        SparseMapView& view) const noexcept {
        const auto row_map_offset = Layout(profile, "dataTable.rowMap", -1);
        const auto data_offset = Layout(profile, "dataTable.rowMapData", 0);
        const auto num_offset = Layout(profile, "dataTable.rowMapNum", 8);
        const auto num_free_offset = Layout(profile, "dataTable.rowMapNumFree", 52);
        const auto max_offset = Layout(profile, "dataTable.rowMapMax", 12);
        const auto stride = Layout(profile, "dataTable.rowMapElementStride", 24);
        const auto row_offset = Layout(profile, "dataTable.rowMapRowOffset", 8);
        const auto flags_data_offset = Layout(profile, "dataTable.rowMapFlagsData", 32);
        const auto flags_num_offset = Layout(profile, "dataTable.rowMapFlagsNum", 40);
        const auto flags_max_offset = Layout(profile, "dataTable.rowMapFlagsMax", 44);
        const auto inline_flags_offset = Layout(profile, "dataTable.rowMapInlineFlags", 16);
        if (map == 0 || row_map_offset < 0 || data_offset < 0 || num_offset < 0 ||
            num_free_offset < 0 ||
            max_offset < 0 || flags_data_offset < 0 || flags_num_offset < 0 ||
            flags_max_offset < 0 || inline_flags_offset < 0 || stride < 16 ||
            stride > 128 || row_offset < 0 ||
            row_offset + static_cast<std::int64_t>(sizeof(std::uintptr_t)) > stride) {
            return false;
        }
        SparseMapView next;
        next.map = map;
        next.stride = stride;
        next.row_offset = row_offset;
        if (!ReadValue(*memory, map + static_cast<std::uintptr_t>(data_offset), next.data) ||
            !ReadValue(*memory, map + static_cast<std::uintptr_t>(num_offset), next.num) ||
            !ReadValue(*memory, map + static_cast<std::uintptr_t>(num_free_offset), next.num_free) ||
            !ReadValue(*memory, map + static_cast<std::uintptr_t>(max_offset), next.max) ||
            !ReadValue(*memory, map + static_cast<std::uintptr_t>(flags_data_offset), next.flags_data) ||
            !ReadValue(*memory, map + static_cast<std::uintptr_t>(flags_num_offset), next.flags_num) ||
            !ReadValue(*memory, map + static_cast<std::uintptr_t>(flags_max_offset), next.flags_max) ||
            next.num < 0 || next.num_free < 0 || next.num_free > next.num ||
            next.num > next.max || next.max > 4096 || next.flags_num < next.num ||
            next.flags_max < next.flags_num || next.flags_num > 4096 ||
            (next.num != 0 && next.data == 0)) {
            return false;
        }
        if (next.num == 0) {
            view = std::move(next);
            return true;
        }
        const auto word_count = static_cast<std::size_t>((next.flags_num + 31) / 32);
        if (word_count == 0 || word_count > 128) return false;
        next.flags.resize(word_count);
        if (next.flags_data != 0) {
            if (!memory->Read(next.flags_data, next.flags.data(),
                              next.flags.size() * sizeof(std::uint32_t))) {
                return false;
            }
        } else if (word_count > 4 || !memory->Read(
                       map + static_cast<std::uintptr_t>(inline_flags_offset),
                       next.flags.data(), next.flags.size() * sizeof(std::uint32_t))) {
            return false;
        }
        view = std::move(next);
        return true;
    }

static BacklaneStatusV1 BACKLANE_CALL BuildId(
        void* user, char* destination, std::size_t* size) noexcept {
        return CopyString(static_cast<State*>(user)->fingerprint.id, destination, size);
    }

static BacklaneStatusV1 BACKLANE_CALL ProfileHash(
        void* user, char* destination, std::size_t* size) noexcept {
        return CopyString(static_cast<State*>(user)->profile.source_hash, destination, size);
    }

static std::uint32_t BACKLANE_CALL FeatureStateThunk(
        void* user, BacklaneStringViewV1 id) noexcept {
        return static_cast<State*>(user)->FeatureState(id);
    }

static std::uint32_t BACKLANE_CALL GameThreadIdThunk(void* user) noexcept {
        auto& state = *static_cast<State*>(user);
        std::scoped_lock lock(state.mutex);
        return state.ServiceAvailableForPublication(BACKLANE_UE5_FRAMEWORK_SERVICE_V1_ID)
            ? static_cast<std::uint32_t>(state.game_thread_id.load(std::memory_order_acquire))
            : 0;
    }

static std::uint64_t BACKLANE_CALL TickSequenceThunk(void* user) noexcept {
        auto& state = *static_cast<State*>(user);
        std::scoped_lock lock(state.mutex);
        return state.ServiceAvailableForPublication(BACKLANE_UE5_FRAMEWORK_SERVICE_V1_ID)
            ? state.tick_sequence.load(std::memory_order_acquire)
            : 0;
    }

static int BACKLANE_CALL IsGameThreadThunk(void* user) noexcept {
        auto& state = *static_cast<State*>(user);
        std::scoped_lock lock(state.mutex);
        if (!state.ServiceAvailableForPublication(BACKLANE_UE5_FRAMEWORK_SERVICE_V1_ID)) {
            return 0;
        }
        const DWORD expected = state.game_thread_id.load(std::memory_order_acquire);
        return expected != 0 && expected == GetCurrentThreadId() ? 1 : 0;
    }

BacklaneStatusV1 ResolveNameIdLocked(
        std::uint32_t name_id, char* destination, std::size_t* size) const noexcept {
        const auto* names = Symbol("ue5.FNamePool");
        if (names == nullptr || !names->Available()) return Status(BACKLANE_STATUS_V1_UNAVAILABLE);
        const auto blocks_offset = Layout(profile, "names.blocksOffset");
        const auto block_bits = Layout(profile, "names.blockBits", 16);
        const auto entry_stride = Layout(profile, "names.entryStride", 2);
        const auto length_shift = Layout(profile, "names.headerLengthShift", 6);
        if (blocks_offset < 0 || block_bits <= 0 || block_bits >= 31 || entry_stride <= 0 ||
            length_shift <= 0 || length_shift >= 16) {
            return Status(BACKLANE_STATUS_V1_UNAVAILABLE, "name layout is unavailable");
        }
        const std::uint32_t block_index = name_id >> block_bits;
        const std::uint32_t entry_offset = name_id & ((1U << block_bits) - 1U);
        std::uintptr_t block_slot{};
        std::uintptr_t block{};
        std::int64_t indexed_blocks_offset{};
        const auto block_stride = static_cast<std::uint64_t>(block_index) *
            sizeof(std::uintptr_t);
        if (block_stride > static_cast<std::uint64_t>((std::numeric_limits<std::int64_t>::max)()) ||
            !AddLayoutOffset(
                blocks_offset, static_cast<std::int64_t>(block_stride), indexed_blocks_offset)) {
            return Status(BACKLANE_STATUS_V1_UNAVAILABLE, "name block layout is invalid");
        }
        if (!AddAddress(
                names->address,
                indexed_blocks_offset,
                block_slot) || !ReadValue(*memory, block_slot, block) || block == 0) {
            return Status(BACKLANE_STATUS_V1_NOT_FOUND, "name block is unavailable");
        }
        std::uintptr_t entry{};
        if (entry_offset != 0 && entry_stride >
                (std::numeric_limits<std::int64_t>::max)() /
                    static_cast<std::int64_t>(entry_offset)) {
            return Status(BACKLANE_STATUS_V1_UNAVAILABLE, "name entry layout is invalid");
        }
        const auto entry_distance = static_cast<std::int64_t>(entry_offset) * entry_stride;
        if (!AddAddress(block, entry_distance, entry)) {
            return Status(BACKLANE_STATUS_V1_NOT_FOUND);
        }
        std::uint16_t header{};
        if (!ReadValue(*memory, entry, header)) return Status(BACKLANE_STATUS_V1_NOT_FOUND);
        const std::size_t length = header >> length_shift;
        const bool wide = (header & 1U) != 0;
        if (length == 0 || length > 1024) {
            return Status(BACKLANE_STATUS_V1_UNAVAILABLE, "invalid name length");
        }
        if (!wide) {
            std::string value(length, '\0');
            if (!memory->Read(entry + sizeof(header), value.data(), value.size())) {
                return Status(BACKLANE_STATUS_V1_NOT_FOUND);
            }
            return CopyString(value, destination, size);
        }
        std::vector<wchar_t> wide_value(length);
        if (!memory->Read(entry + sizeof(header), wide_value.data(), wide_value.size() * sizeof(wchar_t))) {
            return Status(BACKLANE_STATUS_V1_NOT_FOUND);
        }
        const int required = WideCharToMultiByte(
            CP_UTF8, WC_ERR_INVALID_CHARS, wide_value.data(), static_cast<int>(wide_value.size()),
            nullptr, 0, nullptr, nullptr);
        if (required <= 0) return Status(BACKLANE_STATUS_V1_UNAVAILABLE, "wide name decode failed");
        std::string value(static_cast<std::size_t>(required), '\0');
        if (WideCharToMultiByte(
                CP_UTF8, WC_ERR_INVALID_CHARS, wide_value.data(), static_cast<int>(wide_value.size()),
                value.data(), required, nullptr, nullptr) != required) {
            return Status(BACKLANE_STATUS_V1_UNAVAILABLE, "wide name decode failed");
        }
        return CopyString(value, destination, size);
    }

static constexpr std::uint32_t kMaximumScannedNameBlocks = 16;

static constexpr std::uint32_t kMaximumNameBlocks = 8192;

BacklaneStatusV1 FindNameIdLocked(
        const std::string_view name, std::uint32_t& name_id) const noexcept {
        name_id = 0;
        if (name.empty() || name.size() > 1024) {
            return Status(BACKLANE_STATUS_V1_INVALID_ARGUMENT, "name is invalid");
        }
        const auto* names = Symbol("ue5.FNamePool");
        if (names == nullptr || !names->Available()) return Status(BACKLANE_STATUS_V1_UNAVAILABLE);
        const auto blocks_offset = Layout(profile, "names.blocksOffset");
        const auto block_bits = Layout(profile, "names.blockBits", 16);
        const auto entry_stride = Layout(profile, "names.entryStride", 2);
        const auto length_shift = Layout(profile, "names.headerLengthShift", 6);
        if (blocks_offset < 0 || block_bits <= 0 || block_bits >= 31 || entry_stride <= 0 ||
            length_shift <= 0 || length_shift >= 16) {
            return Status(BACKLANE_STATUS_V1_UNAVAILABLE, "name layout is unavailable");
        }
        const auto entries_per_block = static_cast<std::uint64_t>(1) << block_bits;
        const auto block_at = [&](const std::uint32_t block_index, std::uintptr_t& block) {
            std::int64_t slot_offset{};
            std::uintptr_t block_slot{};
            return AddLayoutOffset(
                       blocks_offset,
                       static_cast<std::int64_t>(block_index) * sizeof(std::uintptr_t),
                       slot_offset) &&
                AddAddress(names->address, slot_offset, block_slot) &&
                ReadValue(*memory, block_slot, block) && block != 0;
        };
        std::vector<std::uintptr_t> block_table(kMaximumNameBlocks);
        std::uintptr_t table_base{};
        const bool bulk_table_ok = AddAddress(names->address, blocks_offset, table_base) &&
            memory->Read(table_base, block_table.data(), block_table.size() * sizeof(std::uintptr_t));
        const auto get_block = [&](const std::uint32_t block_index, std::uintptr_t& block) {
            if (bulk_table_ok) {
                block = block_table[block_index];
                return block != 0;
            }
            return block_at(block_index, block);
        };
        // The newest block is found from the block table itself rather than from the allocator
        // cursor that precedes it: that cursor read back as zero, which limited the search to
        // the pool's first block and made every lookup miss. The table is the one the forward
        // direction reads, so a block found here is known to be the one holding its entries.
        std::uint32_t newest_block{};
        bool found_newest = false;
        for (std::uint32_t block_index = kMaximumNameBlocks; block_index-- > 0;) {
            std::uintptr_t block{};
            if (!get_block(block_index, block)) continue;
            newest_block = block_index;
            found_newest = true;
            break;
        }
        if (!found_newest) return Status(BACKLANE_STATUS_V1_NOT_FOUND, "the pool holds no blocks");
        const auto lowest_block = newest_block >= kMaximumScannedNameBlocks
            ? newest_block - kMaximumScannedNameBlocks + 1
            : 0U;
        const std::uint64_t block_byte_span = entries_per_block * static_cast<std::uint64_t>(entry_stride);
        std::vector<std::uint8_t> block_buffer;
        if (block_byte_span <= 1024U * 1024U) {
            block_buffer.resize(static_cast<std::size_t>(block_byte_span));
        }
        for (std::uint32_t block_index = newest_block;; --block_index) {
            std::uintptr_t block{};
            if (!get_block(block_index, block)) {
                if (block_index == lowest_block) break;
                continue;
            }
            // Bulk-read the entire block (typically 128 KB) in one read to avoid up to
            // 131,072 individual memory->Read + HasRange calls per block.
            if (!block_buffer.empty() &&
                memory->Read(block, block_buffer.data(), block_buffer.size())) {
                const auto* const buf = block_buffer.data();
                const std::size_t buf_size = block_buffer.size();
                auto entries = entries_per_block;
                if (block_index == newest_block) {
                    entries = 0;
                    for (std::uint64_t entry_index = entries_per_block; entry_index-- > 0;) {
                        const std::size_t off = static_cast<std::size_t>(entry_index * entry_stride);
                        if (off + sizeof(std::uint16_t) > buf_size) continue;
                        std::uint16_t header{};
                        std::memcpy(&header, buf + off, sizeof(header));
                        if (header != 0) {
                            entries = entry_index + 1;
                            break;
                        }
                    }
                    if (entries == 0) {
                        if (block_index == lowest_block) break;
                        continue;
                    }
                }
                for (std::uint64_t entry_index = entries; entry_index-- > 0;) {
                    const std::size_t off = static_cast<std::size_t>(entry_index * entry_stride);
                    if (off + sizeof(std::uint16_t) + name.size() > buf_size) continue;
                    std::uint16_t header{};
                    std::memcpy(&header, buf + off, sizeof(header));
                    if (static_cast<std::size_t>(header >> length_shift) != name.size()) continue;
                    if (std::memcmp(buf + off + sizeof(header), name.data(), name.size()) != 0) continue;
                    name_id = (block_index << block_bits) | static_cast<std::uint32_t>(entry_index);
                    return Status(BACKLANE_STATUS_V1_OK);
                }
                if (block_index == lowest_block) break;
                continue;
            }
            // Fallback for blocks that cannot be bulk-read in one span.
            auto entries = entries_per_block;
            if (block_index == newest_block) {
                entries = 0;
                for (std::uint64_t entry_index = entries_per_block; entry_index-- > 0;) {
                    std::uintptr_t entry{};
                    if (!AddAddress(
                            block, static_cast<std::int64_t>(entry_index * entry_stride), entry)) {
                        break;
                    }
                    std::uint16_t header{};
                    if (!ReadValue(*memory, entry, header)) break;
                    if (header != 0) {
                        entries = entry_index + 1;
                        break;
                    }
                }
                if (entries == 0) {
                    if (block_index == lowest_block) break;
                    continue;
                }
            }
            for (std::uint64_t entry_index = entries; entry_index-- > 0;) {
                std::uintptr_t entry{};
                if (!AddAddress(
                        block, static_cast<std::int64_t>(entry_index * entry_stride), entry)) {
                    break;
                }
                std::uint16_t header{};
                if (!ReadValue(*memory, entry, header)) break;
                if (static_cast<std::size_t>(header >> length_shift) != name.size()) continue;
                std::string value(name.size(), '\0');
                if (!memory->Read(entry + sizeof(header), value.data(), value.size())) break;
                if (value != name) continue;
                name_id = (block_index << block_bits) | static_cast<std::uint32_t>(entry_index);
                return Status(BACKLANE_STATUS_V1_OK);
            }
            if (block_index == lowest_block) break;
        }
        return Status(BACKLANE_STATUS_V1_NOT_FOUND, "no entry in the pool spells the name");
    }

std::string ResolveNameSnapshotLocked(std::uint32_t name_id) const {
        if (name_id == 0) return {};
        if (const auto cached = name_snapshot_cache.find(name_id);
            cached != name_snapshot_cache.end()) {
            return cached->second;
        }
        char stack_buf[256];
        std::size_t size = sizeof(stack_buf);
        const auto status = ResolveNameIdLocked(name_id, stack_buf, &size);
        if (status.code == BACKLANE_STATUS_V1_OK && size > 1 && size <= sizeof(stack_buf)) {
            std::string value(stack_buf, size - 1);
            name_snapshot_cache.emplace(name_id, value);
            return value;
        }
        if (status.code != BACKLANE_STATUS_V1_BUFFER_TOO_SMALL || size <= 1 || size > 1024) {
            return {};
        }
        std::string value(size, '\0');
        if (ResolveNameIdLocked(name_id, value.data(), &size).code != BACKLANE_STATUS_V1_OK) {
            return {};
        }
        value.resize(size - 1);
        name_snapshot_cache.emplace(name_id, value);
        return value;
    }

std::string ResolveNameForScanLocked(std::uint32_t name_id) const {
        if (name_id == 0) return {};
        if (const auto cached = name_snapshot_cache.find(name_id);
            cached != name_snapshot_cache.end()) {
            return cached->second;
        }
        std::string value = ResolveNameSnapshotLocked(name_id);
        if (!value.empty()) name_snapshot_cache.emplace(name_id, value);
        return value;
    }

[[nodiscard]] bool ResolveFTextBytesLocked(
        const std::array<std::uint8_t, 16>& ftext_bytes,
        std::string& value) const {
        value = ReadUe5FTextUtf8(profile, resolution, *memory, ftext_bytes);
        return !value.empty();
    }

[[nodiscard]] bool EnsureRegisteredStringTablesBindingLocked() const noexcept {
        auto& binding = registered_string_tables;
        if (binding.object_generation != object_generation) {
            binding = {};
            binding.object_generation = object_generation;
        }
        if (binding.attempted) {
            return binding.function != 0 && binding.receiver != 0;
        }
        if (!ObjectFindAvailable() || !process_event_invoker) return false;
        try {
            std::uintptr_t function{};
            std::uintptr_t library_class{};
            if (!FindExactObjectLocked(
                    L"/Script/Engine.KismetStringTableLibrary.GetRegisteredStringTables",
                    function) ||
                !ReadPointerAt(*memory, function, Layout(profile, "object.outer"),
                    library_class) ||
                !ReadPointerAt(*memory, library_class,
                    Layout(profile, "uclass.classDefaultObject"),
                    binding.receiver) ||
                binding.receiver == 0) {
                return false;
            }
            std::uint8_t num_parms{};
            std::uint16_t parms_size{};
            std::uint16_t return_offset{};
            if (!ReadValue(*memory,
                    function + Layout(profile, "ufunction.numParms"), num_parms) ||
                !ReadValue(*memory,
                    function + Layout(profile, "ufunction.parmsSize"), parms_size) ||
                !ReadValue(*memory,
                    function + Layout(profile, "ufunction.returnValueOffset"),
                    return_offset) ||
                num_parms != 1 || parms_size != 16 || return_offset != 0 ||
                parms_size > binding.parameters.size()) {
                binding.receiver = 0;
                return false;
            }
            binding.parms_size = parms_size;
            binding.return_offset = return_offset;
            binding.function = function;
            binding.attempted = true;
            return true;
        } catch (...) {
            binding.function = 0;
            binding.receiver = 0;
            binding.attempted = false;
            return false;
        }
    }

[[nodiscard]] bool ResolveRegisteredStringTableIdLocked(
        const std::string_view short_name,
        std::uint64_t& table_id) const noexcept {
        table_id = 0;
        if (short_name.empty() ||
            GetCurrentThreadId() != game_thread_id.load(std::memory_order_acquire) ||
            !EnsureRegisteredStringTablesBindingLocked()) {
            return false;
        }
        auto& binding = registered_string_tables;
        std::memset(binding.parameters.data(), 0, binding.parms_size);
        try {
            if (!ReadableRange(*memory, binding.receiver, 0x20U) ||
                !ReadableRange(*memory, binding.function, 0x20U) ||
                !InvokeNativeProcessEventLocked(
                    binding.receiver, binding.function,
                    binding.parameters.data(), binding.parms_size)) {
                return false;
            }
        } catch (...) {
            return false;
        }
        const auto data_offset = Layout(profile, "tarray.data");
        const auto num_offset = Layout(profile, "tarray.num");
        const auto max_offset = Layout(profile, "tarray.max");
        if (data_offset < 0 || num_offset < 0 || max_offset < 0 ||
            binding.return_offset > binding.parms_size ||
            static_cast<std::size_t>(data_offset) + sizeof(std::uintptr_t) >
                binding.parms_size - binding.return_offset ||
            static_cast<std::size_t>(num_offset) + sizeof(std::int32_t) >
                binding.parms_size - binding.return_offset ||
            static_cast<std::size_t>(max_offset) + sizeof(std::int32_t) >
                binding.parms_size - binding.return_offset) {
            return false;
        }
        std::uintptr_t array_data{};
        std::int32_t array_count{};
        std::int32_t array_capacity{};
        std::memcpy(&array_data,
            binding.parameters.data() + binding.return_offset + data_offset,
            sizeof(array_data));
        std::memcpy(&array_count,
            binding.parameters.data() + binding.return_offset + num_offset,
            sizeof(array_count));
        std::memcpy(&array_capacity,
            binding.parameters.data() + binding.return_offset + max_offset,
            sizeof(array_capacity));
        if (array_count < 0 || array_capacity < array_count ||
            array_capacity > 4096 ||
            (array_count != 0 && array_data == 0)) {
            return false;
        }
        const std::string short_owned(short_name);
        int best_score{};
        std::uint64_t best_id{};
        for (std::int32_t index{}; index < array_count; ++index) {
            std::uintptr_t entry{};
            if (!AddAddress(
                    array_data, static_cast<std::int64_t>(index) * 8, entry)) {
                continue;
            }
            std::uint32_t comparison_index{};
            std::uint32_t number{};
            if (!ReadValue(*memory, entry, comparison_index) ||
                !ReadValue(*memory, entry + sizeof(comparison_index), number)) {
                continue;
            }
            std::string name;
            if (!ResolveFNameLocked(comparison_index, number, name) || name.empty()) {
                continue;
            }
            int score{};
            if (name == short_owned) {
                score = 3;
            } else if (name.size() > short_owned.size() &&
                       name.compare(name.size() - short_owned.size() - 1U,
                           short_owned.size() + 1U,
                           "." + short_owned) == 0) {
                score = 2;
            } else if (name.size() > short_owned.size() &&
                       name.compare(name.size() - short_owned.size() - 1U,
                           short_owned.size() + 1U,
                           "/" + short_owned) == 0) {
                score = 1;
            }
            if (score > best_score) {
                best_score = score;
                best_id = static_cast<std::uint64_t>(comparison_index) |
                    (static_cast<std::uint64_t>(number) << 32U);
                if (score == 3) break;
            }
        }
        if (best_score == 0 || best_id == 0) return false;
        table_id = best_id;
        return true;
    }

[[nodiscard]] bool EnsureStringTableEntryBindingLocked(
        const wchar_t* const table_object_path,
        StringTableEntryBinding& binding) const noexcept {
        if (binding.object_generation != object_generation) {
            binding = {};
            binding.object_generation = object_generation;
            string_table_binding_failure_code = 0;
        }
        if (binding.attempted) {
            return binding.function != 0 && binding.receiver != 0 &&
                binding.table_id != 0;
        }
        ++string_table_binding_attempts;
        if (!ObjectFindAvailable() || !process_event_invoker) {
            ++string_table_binding_failures;
            string_table_binding_failure_code = 1;
            return false;
        }
        try {
            std::uintptr_t function{};
            std::uintptr_t library_class{};
            std::uintptr_t table_object{};
            if (!FindExactObjectLocked(
                    L"/Script/Engine.KismetTextLibrary.TextFromStringTable",
                    function) ||
                !ReadPointerAt(*memory, function, Layout(profile, "object.outer"),
                    library_class) ||
                !ReadPointerAt(*memory, library_class,
                    Layout(profile, "uclass.classDefaultObject"),
                    binding.receiver) ||
                binding.receiver == 0 ||
                !FindExactObjectLocked(
                    table_object_path, table_object) ||
                table_object == 0) {
                ++string_table_binding_failures;
                string_table_binding_failure_code = 2;
                return false;
            }
            std::uint8_t num_parms{};
            std::uint16_t parms_size{};
            std::uint16_t return_offset{};
            if (!ReadValue(*memory,
                    function + Layout(profile, "ufunction.numParms"), num_parms) ||
                !ReadValue(*memory,
                    function + Layout(profile, "ufunction.parmsSize"), parms_size) ||
                !ReadValue(*memory,
                    function + Layout(profile, "ufunction.returnValueOffset"),
                    return_offset) ||
                num_parms != 3 || parms_size != 40 || return_offset != 24 ||
                parms_size > binding.parameters.size()) {
                binding.receiver = 0;
                ++string_table_binding_failures;
                string_table_binding_failure_code = 3;
                return false;
            }
            const auto name_offset = Layout(profile, "object.nameOffset", -1);
            std::uint32_t table_index{};
            std::uint32_t table_number{};
            if (name_offset < 0 ||
                !ReadValue(*memory,
                    table_object + static_cast<std::uintptr_t>(name_offset),
                    table_index) ||
                !ReadValue(*memory,
                    table_object + static_cast<std::uintptr_t>(name_offset) +
                        sizeof(table_index),
                    table_number) ||
                table_index == 0) {
                binding.receiver = 0;
                ++string_table_binding_failures;
                string_table_binding_failure_code = 4;
                return false;
            }
            std::string table_short_name;
            static_cast<void>(ResolveFNameLocked(
                table_index, table_number, table_short_name));
            std::uint64_t registered_table_id{};
            if (!table_short_name.empty() &&
                ResolveRegisteredStringTableIdLocked(
                    table_short_name, registered_table_id) &&
                registered_table_id != 0) {
                binding.table_id = registered_table_id;
            } else {
                binding.table_id = static_cast<std::uint64_t>(table_index) |
                    (static_cast<std::uint64_t>(table_number) << 32U);
            }
            binding.table_offset = 0;
            binding.key_offset = 8;
            binding.return_offset = return_offset;
            binding.function = function;
            binding.parms_size = parms_size;
            binding.attempted = true;
            string_table_binding_failure_code = 0;
            return true;
        } catch (...) {
            binding.function = 0;
            binding.receiver = 0;
            binding.table_id = 0;
            binding.attempted = false;
            ++string_table_binding_failures;
            string_table_binding_failure_code = 5;
            return false;
        }
    }

[[nodiscard]] bool ResolveStringTableEntryLockedImpl(
        const std::string_view key,
        const wchar_t* const table_object_path,
        StringTableEntryBinding& binding,
        std::string& value) const noexcept {
        value.clear();
        string_table_last_key.assign(key.data(), key.size());
        string_table_last_value.clear();
        ++string_table_call_count;
        if (key.empty() || key.size() > 256 ||
            GetCurrentThreadId() != game_thread_id.load(std::memory_order_acquire) ||
            !EnsureStringTableEntryBindingLocked(table_object_path, binding)) {
            if (!key.empty() && key.size() <= 256 &&
                GetCurrentThreadId() != game_thread_id.load(std::memory_order_acquire)) {
                ++string_table_thread_rejections;
            }
            return false;
        }
        if (binding.table_offset > binding.parameters.size() ||
            sizeof(binding.table_id) >
                binding.parameters.size() - binding.table_offset ||
            binding.key_offset > binding.parameters.size() ||
            sizeof(NativeUtf16StringHeader) >
                binding.parameters.size() - binding.key_offset ||
            binding.parms_size > binding.parameters.size()) {
            ++string_table_binding_failures;
            string_table_binding_failure_code = 6;
            return false;
        }
        const int source_size = static_cast<int>(key.size());
        const int count = MultiByteToWideChar(
            CP_UTF8, MB_ERR_INVALID_CHARS, key.data(), source_size, nullptr, 0);
        if (count <= 0 || count >= (std::numeric_limits<std::int32_t>::max)() - 1) {
            return false;
        }
        std::vector<wchar_t> key_storage(static_cast<std::size_t>(count) + 1U);
        if (MultiByteToWideChar(
                CP_UTF8, MB_ERR_INVALID_CHARS, key.data(), source_size,
                key_storage.data(), count) != count) {
            return false;
        }
        key_storage[static_cast<std::size_t>(count)] = L'\0';
        NativeUtf16StringHeader key_header;
        key_header.data = key_storage.data();
        key_header.count = count + 1;
        key_header.capacity = count + 1;
        std::memset(binding.parameters.data(), 0, binding.parms_size);
        std::memcpy(
            binding.parameters.data() + binding.table_offset,
            &binding.table_id, sizeof(binding.table_id));
        std::memcpy(
            binding.parameters.data() + binding.key_offset,
            &key_header, sizeof(key_header));
        try {
            if (!ReadableRange(*memory, binding.receiver, 0x20U) ||
                !ReadableRange(*memory, binding.function, 0x20U) ||
                !InvokeNativeProcessEventLocked(
                    binding.receiver, binding.function,
                    binding.parameters.data(), binding.parms_size)) {
                ++string_table_binding_failures;
                string_table_binding_failure_code = 7;
                return false;
            }
        } catch (...) {
            ++string_table_binding_failures;
            string_table_binding_failure_code = 8;
            return false;
        }
        constexpr std::uint16_t kFTextSize = 16;
        if (binding.return_offset > binding.parms_size ||
            kFTextSize > binding.parms_size - binding.return_offset) {
            ++string_table_binding_failures;
            string_table_binding_failure_code = 9;
            return false;
        }
        std::array<std::uint8_t, kFTextSize> ftext_bytes{};
        std::memcpy(ftext_bytes.data(),
            binding.parameters.data() + binding.return_offset, ftext_bytes.size());
        const bool converted = ResolveFTextBytesLocked(ftext_bytes, value);
        const bool decoded = converted && !value.empty() &&
            value != "<MISSING STRING TABLE ENTRY>";
        if (converted && !decoded && value == "<MISSING STRING TABLE ENTRY>") {
            value.clear();
        }
        if (decoded) {
            ++string_table_success_count;
            string_table_last_value = value;
        } else {
            string_table_binding_failure_code = value.empty() ? 10 : 9;
        }
        return decoded;
    }

[[nodiscard]] bool ResolveStringTableEntryLocked(
        const std::string_view key, std::string& value) const noexcept {
        return ResolveStringTableEntryLockedImpl(
            key, L"/Game/Text/ST_ActorName.ST_ActorName",
            string_table_entry, value);
    }

[[nodiscard]] bool ResolveFTextLocked(
        const std::uintptr_t ftext_address, std::string& value) const {
        std::array<std::uint8_t, 16> bytes{};
        value.clear();
        return ftext_address != 0 &&
            memory->Read(ftext_address, bytes.data(), bytes.size()) &&
            ResolveFTextBytesLocked(bytes, value);
    }

BacklaneStatusV1 ResolveFTextAddress(
        const std::uintptr_t address, char* destination, std::size_t* size) noexcept {
        if (size == nullptr || address == 0) return Status(BACKLANE_STATUS_V1_INVALID_ARGUMENT);
        std::scoped_lock lock(mutex);
        if (!ServiceAvailableForPublication(BACKLANE_UE5_NAMES_SERVICE_V1_ID)) {
            return Status(BACKLANE_STATUS_V1_UNAVAILABLE, "UE5 names service is unavailable");
        }
        std::string value;
        try {
            if (!ResolveFTextLocked(address, value)) {
                return Status(BACKLANE_STATUS_V1_NOT_FOUND, "FText is unreadable");
            }
        } catch (...) {
            return Status(BACKLANE_STATUS_V1_FAILED, "FText decode failed");
        }
        return CopyString(value, destination, size);
    }

[[nodiscard]] bool ReadReflectedObjectNameLocked(
        const std::uintptr_t object,
        std::string& name) const {
        std::uintptr_t name_address{};
        std::uint32_t name_id{};
        if (!AddAddress(object, Layout(profile, "object.nameOffset"), name_address) ||
            !ReadValue(*memory, name_address, name_id)) {
            return false;
        }
        std::array<char, 1025> resolved{};
        std::size_t resolved_size = resolved.size();
        if (ResolveNameIdLocked(name_id, resolved.data(), &resolved_size).code !=
                BACKLANE_STATUS_V1_OK ||
            resolved_size <= 1 || resolved_size > resolved.size()) {
            return false;
        }
        name.assign(resolved.data(), resolved_size - 1U);
        return !name.empty();
    }

[[nodiscard]] bool FindExactObjectLocked(
        const wchar_t* const path,
        std::uintptr_t& object) const noexcept {
        object = 0;
        if (path == nullptr || !ObjectFindAvailable() || object_registry.items == 0) return false;
        object = object_lookup(path);
        if (object == 0) return false;

        std::uintptr_t index_address{};
        std::int32_t internal_index{-1};
        if (!AddAddress(object, Layout(profile, "object.internalIndex"), index_address) ||
            !ReadValue(*memory, index_address, internal_index) || internal_index < 0 ||
            static_cast<std::uint64_t>(internal_index) >= object_registry.count) {
            object = 0;
            return false;
        }
        std::uintptr_t slot_object{};
        std::uint32_t serial{};
        if (!ReadObjectSlot(*memory, object_registry, static_cast<std::uint32_t>(internal_index),
                slot_object, serial) || slot_object != object) {
            object = 0;
            return false;
        }
        return true;
    }

[[nodiscard]] bool ResolveFNameLocked(
        const std::uint32_t comparison_index,
        const std::uint32_t number,
        std::string& value) const {
        if (comparison_index == 0) {
            value = "None";
            return true;
        }
        value = ResolveNameSnapshotLocked(comparison_index);
        if (value.empty()) return false;
        if (number != 0) {
            value += '_';
            value += std::to_string(number - 1U);
        }
        return value.size() <= 128u;
    }

[[nodiscard]] bool ReadReflectedFieldClassNameLocked(
        const std::uintptr_t field,
        std::string& name) const {
        std::uintptr_t field_class{};
        std::uintptr_t name_address{};
        std::uint32_t name_id{};
        return ReadPointerAt(
                   *memory, field, Layout(profile, "ffield.class"), field_class) &&
            AddAddress(
                field_class, Layout(profile, "ffieldClass.name"), name_address) &&
            ReadValue(*memory, name_address, name_id) &&
            !(name = ResolveNameSnapshotLocked(name_id)).empty();
    }

struct ReflectedPropertyInfo {
        std::uintptr_t property{};
        std::uintptr_t next{};
        std::string name;
        std::string type;
        std::int32_t array_dim{};
        std::int32_t element_size{};
        std::int32_t offset{};
        std::uintptr_t structure{};
    };

[[nodiscard]] bool ReadReflectedPropertyLocked(
        const std::uintptr_t property,
        ReflectedPropertyInfo& info) const {
        std::uintptr_t name_address{};
        std::uintptr_t next_address{};
        std::uint32_t name_id{};
        ReflectedPropertyInfo candidate;
        candidate.property = property;
        if (property == 0 ||
            !AddAddress(property, Layout(profile, "ffield.name"), name_address) ||
            !AddAddress(
                property, Layout(profile, "fproperty.propertyLinkNext"), next_address) ||
            !ReadValue(*memory, name_address, name_id) ||
            !ReadValue(
                *memory, property + Layout(profile, "fproperty.arrayDim"),
                candidate.array_dim) ||
            !ReadValue(
                *memory, property + Layout(profile, "fproperty.elementSize"),
                candidate.element_size) ||
            !ReadValue(
                *memory, property + Layout(profile, "fproperty.offsetInternal"),
                candidate.offset) ||
            !ReadValue(*memory, next_address, candidate.next) ||
            !(candidate.name = ResolveNameSnapshotLocked(name_id)).size() ||
            !ReadReflectedFieldClassNameLocked(property, candidate.type)) {
            return false;
        }
        if (candidate.type == "StructProperty" &&
            !ReadPointerAt(
                *memory, property, Layout(profile, "fstructProperty.struct"),
                candidate.structure)) {
            return false;
        }
        info = std::move(candidate);
        return true;
    }

[[nodiscard]] bool ObjectHandleLocked(
        const std::uintptr_t object,
        BacklaneGenerationHandleV1& handle) const noexcept {
        handle = {};
        std::uintptr_t index_address{};
        std::int32_t index{-1};
        if (object == 0 || object_registry.items == 0 ||
            !AddAddress(object, Layout(profile, "object.internalIndex"), index_address) ||
            !ReadValue(*memory, index_address, index) || index < 0 ||
            static_cast<std::uint64_t>(index) >= object_registry.count) {
            return false;
        }
        std::uintptr_t registered{};
        std::uint32_t serial{};
        if (!ReadObjectSlot(
                *memory, object_registry, static_cast<std::uint32_t>(index),
                registered, serial) || registered != object) {
            return false;
        }
        handle = {
            EncodeObjectHandle(static_cast<std::uint32_t>(index), serial),
            object_generation};
        return true;
    }

[[nodiscard]] bool ResolveObjectHandleLocked(
        const BacklaneGenerationHandleV1 handle,
        std::uintptr_t& object) const noexcept {
        object = 0;
        if (handle.generation != object_generation || handle.id == 0) return false;
        const std::uint32_t encoded_index = static_cast<std::uint32_t>(handle.id);
        if (encoded_index == 0) return false;
        const std::uint32_t index = encoded_index - 1U;
        const std::uint32_t serial = static_cast<std::uint32_t>(handle.id >> 32U);
        std::uint32_t observed_serial{};
        return ReadObjectSlot(*memory, object_registry, index, object, observed_serial) &&
            object != 0 && observed_serial == serial;
    }

[[nodiscard]] bool IsClassDerivedFromLocked(
        std::uintptr_t candidate,
        const std::uintptr_t expected_base) const noexcept {
        constexpr std::size_t kMaximumDepth = 128;
        for (std::size_t depth{};
             candidate != 0 && depth < kMaximumDepth;
             ++depth) {
            if (candidate == expected_base) return true;
            std::uintptr_t next{};
            if (!ReadValue(
                    *memory,
                    candidate + Layout(profile, "ustruct.superStruct"),
                    next) || next == candidate) {
                return false;
            }
            candidate = next;
        }
        return false;
    }

[[nodiscard]] std::string ObjectPathLocked(
        std::uintptr_t object) const {
        constexpr std::size_t kMaximumDepth = 64;
        std::vector<std::string> names;
        names.reserve(8);
        for (std::size_t depth{}; object != 0 && depth < kMaximumDepth; ++depth) {
            std::string name;
            if (!ReadReflectedObjectNameLocked(object, name)) return {};
            names.push_back(std::move(name));
            std::uintptr_t outer{};
            if (!ReadValue(
                    *memory, object + Layout(profile, "object.outer"), outer) ||
                outer == object) {
                return {};
            }
            object = outer;
        }
        if (object != 0 || names.empty()) return {};
        std::string path;
        for (auto iterator = names.rbegin(); iterator != names.rend(); ++iterator) {
            if (!path.empty()) path.push_back('.');
            path.append(*iterator);
        }
        return path;
    }

[[nodiscard]] bool ReadReflectedBoolParameterLocked(
        const ReflectedPropertyInfo& property,
        const std::uint16_t parms_size,
        ReflectedBoolParameter& parameter) const noexcept {
        std::uint8_t field_size{};
        std::uint8_t byte_offset{};
        std::uint8_t byte_mask{};
        std::uint8_t field_mask{};
        if (property.type != "BoolProperty" || property.array_dim != 1 ||
            property.element_size != 1 || property.offset < 0 ||
            !ReadValue(
                *memory,
                property.property + Layout(profile, "fboolProperty.fieldSize"),
                field_size) ||
            !ReadValue(
                *memory,
                property.property + Layout(profile, "fboolProperty.byteOffset"),
                byte_offset) ||
            !ReadValue(
                *memory,
                property.property + Layout(profile, "fboolProperty.byteMask"),
                byte_mask) ||
            !ReadValue(
                *memory,
                property.property + Layout(profile, "fboolProperty.fieldMask"),
                field_mask) ||
            field_size == 0 || byte_offset >= field_size || byte_mask == 0 ||
            field_mask == 0 || (byte_mask & field_mask) != byte_mask ||
            static_cast<std::uint64_t>(property.offset) + byte_offset >= parms_size ||
            static_cast<std::uint64_t>(property.offset) + byte_offset >
                (std::numeric_limits<std::uint16_t>::max)()) {
            return false;
        }
        parameter = {
            static_cast<std::uint16_t>(
                static_cast<std::uint32_t>(property.offset) + byte_offset),
            field_mask,
            byte_mask};
        return true;
    }

struct Ue5StructFieldSpec {
        std::string_view name;
        std::string_view type;
        std::string_view structure;
        std::int32_t offset{};
        std::int32_t element_size{};
        std::uint8_t bool_mask{};
    };

[[nodiscard]] bool FindReflectedPropertyLocked(
        std::uintptr_t structure,
        const std::string_view name,
        ReflectedPropertyInfo& result,
        const bool include_super) const {
        constexpr std::size_t kMaximumClassDepth = 128;
        constexpr std::size_t kMaximumProperties = 512;
        for (std::size_t depth{};
             structure != 0 && depth < kMaximumClassDepth;
             ++depth) {
            std::uintptr_t property{};
            if (!ReadValue(
                    *memory,
                    structure + Layout(profile, "ustruct.propertyLink"),
                    property)) {
                return false;
            }
            for (std::size_t count{}; property != 0 && count < kMaximumProperties; ++count) {
                ReflectedPropertyInfo info;
                if (!ReadReflectedPropertyLocked(property, info)) return false;
                if (info.name == name) {
                    result = std::move(info);
                    return true;
                }
                if (info.next == property) return false;
                property = info.next;
            }
            if (property != 0 || !include_super) return false;
            std::uintptr_t next{};
            if (!ReadValue(
                    *memory,
                    structure + Layout(profile, "ustruct.superStruct"),
                    next) || next == structure) {
                return false;
            }
            structure = next;
        }
        return false;
    }

[[nodiscard]] bool ValidateStructFieldLocked(
        const std::uintptr_t structure,
        const Ue5StructFieldSpec& expected,
        const bool include_super = false) const {
        ReflectedPropertyInfo property;
        if (!FindReflectedPropertyLocked(
                structure, expected.name, property, include_super) ||
            property.array_dim != 1 || property.offset != expected.offset ||
            property.element_size != expected.element_size) {
            return false;
        }
        const bool byte_like = expected.type == "ByteLike" &&
            (property.type == "ByteProperty" || property.type == "EnumProperty" ||
                property.type == "UInt8Property");
        if (!byte_like && property.type != expected.type) return false;
        if (!expected.structure.empty()) {
            std::uintptr_t nested{};
            std::string name;
            if (!ReadPointerAt(
                    *memory, property.property,
                    Layout(profile, "fstructProperty.struct"), nested) ||
                !ReadReflectedObjectNameLocked(nested, name) ||
                name != expected.structure) {
                return false;
            }
        }
        if (expected.bool_mask != 0) {
            ReflectedBoolParameter reflected;
            const auto extent = static_cast<std::uint16_t>(
                static_cast<std::uint32_t>(expected.offset) + 1U);
            if (!ReadReflectedBoolParameterLocked(property, extent, reflected) ||
                reflected.byte_offset != expected.offset ||
                reflected.field_mask != expected.bool_mask) {
                return false;
            }
        }
        return true;
    }

[[nodiscard]] bool BuildAhudFunctionBindingLocked(
        const std::uintptr_t function,
        const AhudFunctionKind kind,
        AhudFunctionBinding& binding) const {
        try {
            const AhudFunctionSpec spec = AhudSpec(kind);
            if (spec.name.empty() || spec.parameters.empty() ||
                spec.parameters.size() > kMaximumAhudParameters) {
                return false;
            }

            std::string function_name;
            if (!ReadReflectedObjectNameLocked(function, function_name) ||
                function_name != spec.name) {
                return false;
            }
            std::uintptr_t class_object{};
            std::uintptr_t outer_object{};
            if (!ReadPointerAt(
                    *memory, function, Layout(profile, "object.class"), class_object) ||
                !ReadPointerAt(
                    *memory, function, Layout(profile, "object.outer"), outer_object)) {
                return false;
            }
            std::string class_name;
            std::string outer_name;
            if (!ReadReflectedObjectNameLocked(class_object, class_name) ||
                !ReadReflectedObjectNameLocked(outer_object, outer_name) ||
                class_name != "Function" || outer_name != "HUD") {
                return false;
            }

            std::uintptr_t property{};
            std::uint8_t num_parms{};
            std::uint16_t parms_size{};
            std::uint16_t return_value_offset{};
            if (!ReadPointerAt(
                    *memory, function, Layout(profile, "ustruct.propertyLink"), property) ||
                !ReadValue(
                    *memory, function + Layout(profile, "ufunction.numParms"), num_parms) ||
                !ReadValue(
                    *memory, function + Layout(profile, "ufunction.parmsSize"), parms_size) ||
                !ReadValue(
                    *memory,
                    function + Layout(profile, "ufunction.returnValueOffset"),
                    return_value_offset) ||
                num_parms != spec.parameters.size() || parms_size != spec.parms_size) {
                return false;
            }
            const bool has_return_value = std::ranges::any_of(
                spec.parameters,
                [](const AhudParameterSpec& parameter) { return parameter.return_value; });
            if (!has_return_value &&
                return_value_offset != (std::numeric_limits<std::uint16_t>::max)()) {
                return false;
            }

            AhudFunctionBinding candidate;
            candidate.function = function;
            candidate.parms_size = parms_size;
            std::array<bool, kMaximumAhudParameters> found{};
            std::size_t property_count{};
            while (property != 0 && property_count < kMaximumAhudParameters) {
                std::uintptr_t next{};
                std::uintptr_t property_name_address{};
                std::uintptr_t next_address{};
                std::uint32_t property_name_id{};
                std::int32_t array_dim{};
                std::int32_t element_size{};
                std::int32_t offset{};
                if (!AddAddress(
                        property, Layout(profile, "ffield.name"), property_name_address) ||
                    !AddAddress(
                        property,
                        Layout(profile, "fproperty.propertyLinkNext"),
                        next_address) ||
                    !ReadValue(*memory, property_name_address, property_name_id) ||
                    !ReadValue(
                        *memory,
                        property + Layout(profile, "fproperty.arrayDim"),
                        array_dim) ||
                    !ReadValue(
                        *memory,
                        property + Layout(profile, "fproperty.elementSize"),
                        element_size) ||
                    !ReadValue(
                        *memory,
                        property + Layout(profile, "fproperty.offsetInternal"),
                        offset) ||
                    !ReadValue(*memory, next_address, next)) {
                    return false;
                }

                const std::string property_name =
                    ResolveNameSnapshotLocked(property_name_id);
                std::string property_type;
                if (property_name.empty() ||
                    !ReadReflectedFieldClassNameLocked(property, property_type) ||
                    array_dim != 1 || element_size <= 0 || offset < 0 ||
                    static_cast<std::uint64_t>(offset) +
                            static_cast<std::uint64_t>(element_size) >
                        parms_size) {
                    return false;
                }

                std::size_t parameter_index = spec.parameters.size();
                for (std::size_t index{}; index < spec.parameters.size(); ++index) {
                    if (spec.parameters[index].name == property_name) {
                        parameter_index = index;
                        break;
                    }
                }
                if (parameter_index == spec.parameters.size() || found[parameter_index]) {
                    return false;
                }
                const AhudParameterSpec& parameter = spec.parameters[parameter_index];
                if (parameter.type != property_type ||
                    parameter.element_size != element_size ||
                    static_cast<std::uint64_t>(offset) >
                        (std::numeric_limits<std::uint16_t>::max)()) {
                    return false;
                }

                if (!parameter.structure.empty()) {
                    std::uintptr_t structure{};
                    std::string structure_name;
                    if (!ReadPointerAt(
                            *memory,
                            property,
                            Layout(profile, "fstructProperty.struct"),
                            structure) ||
                        !ReadReflectedObjectNameLocked(structure, structure_name) ||
                        structure_name != parameter.structure) {
                        return false;
                    }
                }

                candidate.offsets[parameter_index] =
                    static_cast<std::uint16_t>(offset);
                if (parameter.type == "BoolProperty") {
                    std::uint8_t field_size{};
                    std::uint8_t byte_offset{};
                    std::uint8_t byte_mask{};
                    std::uint8_t field_mask{};
                    if (!ReadValue(
                            *memory,
                            property + Layout(profile, "fboolProperty.fieldSize"),
                            field_size) ||
                        !ReadValue(
                            *memory,
                            property + Layout(profile, "fboolProperty.byteOffset"),
                            byte_offset) ||
                        !ReadValue(
                            *memory,
                            property + Layout(profile, "fboolProperty.byteMask"),
                            byte_mask) ||
                        !ReadValue(
                            *memory,
                            property + Layout(profile, "fboolProperty.fieldMask"),
                            field_mask) ||
                        field_size == 0 || byte_offset >= field_size ||
                        byte_mask == 0 || field_mask == 0 ||
                        (byte_mask & field_mask) != byte_mask ||
                        static_cast<std::uint64_t>(offset) + byte_offset >= parms_size ||
                        static_cast<std::uint64_t>(offset) + byte_offset >
                            (std::numeric_limits<std::uint16_t>::max)()) {
                        return false;
                    }
                    candidate.bool_parameters[parameter_index] = {
                        static_cast<std::uint16_t>(
                            static_cast<std::uint32_t>(offset) + byte_offset),
                        field_mask,
                        byte_mask};
                }
                if (parameter.return_value &&
                    return_value_offset != static_cast<std::uint16_t>(offset)) {
                    return false;
                }

                found[parameter_index] = true;
                ++property_count;
                property = next;
            }
            if (property != 0 || property_count != spec.parameters.size() ||
                !std::ranges::all_of(
                    std::span(found).first(spec.parameters.size()),
                    [](const bool value) { return value; })) {
                return false;
            }
            binding = candidate;
            return true;
        } catch (...) {
            return false;
        }
    }

void RefreshAhudBindingLocked() noexcept {
        try {
            if (!AhudFeatureAvailable() || object_registry.items == 0 ||
                object_registry.count == 0) {
                ahud_binding.store({}, std::memory_order_release);
                return;
            }
            if (!ahud_demand.load(std::memory_order_acquire)) return;
            const auto current = ahud_binding.load(std::memory_order_acquire);
            if (current && current->object_generation == object_generation) return;
            if (ahud_discovery.object_generation != object_generation) {
                InvalidateAhudBindingLocked();
            }
            if (ahud_discovery.discovery_complete) return;

            constexpr std::uint32_t kDiscoveryBatch = 4096;
            const std::uint32_t end = (std::min)(
                object_registry.count,
                ahud_discovery.next_object_index + kDiscoveryBatch);
            for (std::uint32_t index = ahud_discovery.next_object_index;
                 index < end;
                 ++index) {
                std::uintptr_t object{};
                std::uint32_t serial{};
                if (!ReadObjectSlot(
                        *memory, object_registry, index, object, serial) ||
                    object == 0) {
                    continue;
                }
                std::string name;
                if (!ReadReflectedObjectNameLocked(object, name)) continue;
                for (std::size_t function_index{};
                     function_index < kAhudFunctionCount;
                     ++function_index) {
                    if (ahud_discovery.functions[function_index]) continue;
                    const auto kind = static_cast<AhudFunctionKind>(function_index);
                    if (AhudSpec(kind).name != name) continue;
                    AhudFunctionBinding candidate;
                    if (BuildAhudFunctionBindingLocked(object, kind, candidate)) {
                        ahud_discovery.functions[function_index] = candidate;
                    }
                    break;
                }
            }
            ahud_discovery.next_object_index = end;
            const bool complete = std::ranges::all_of(
                ahud_discovery.functions,
                [](const auto& function) { return function.has_value(); });
            if (complete) {
                auto binding = std::make_shared<AhudBinding>();
                binding->object_generation = object_generation;
                for (std::size_t index{}; index < kAhudFunctionCount; ++index) {
                    binding->functions[index] = *ahud_discovery.functions[index];
                }
                ahud_binding.store(std::move(binding), std::memory_order_release);
                ahud_discovery.discovery_complete = true;
            } else if (end == object_registry.count) {
                ahud_discovery.discovery_complete = true;
            }
        } catch (...) {
            ahud_discovery.discovery_complete = true;
        }
    }

[[nodiscard]] static const AhudFunctionBinding* AhudFunction(
        const AhudFrameCallContext* context,
        const AhudFunctionKind kind) noexcept {
        if (context == nullptr || context->hud == 0 || context->binding == nullptr ||
            context->invoker == nullptr || !*context->invoker) {
            return nullptr;
        }
        const auto index = AhudIndex(kind);
        if (index >= context->binding->functions.size()) return nullptr;
        const auto& function = context->binding->functions[index];
        return function.function != 0 && function.parms_size != 0
            ? &function
            : nullptr;
    }

static bool WriteAhudBytes(
        const AhudFunctionBinding& function,
        const std::size_t parameter_index,
        const void* const source,
        const std::size_t size,
        std::span<std::uint8_t> destination) noexcept {
        if (source == nullptr || parameter_index >= function.offsets.size()) return false;
        const std::size_t offset = function.offsets[parameter_index];
        if (offset > destination.size() || size > destination.size() - offset ||
            destination.size() < function.parms_size) {
            return false;
        }
        std::memcpy(destination.data() + offset, source, size);
        return true;
    }

static bool ReadAhudBytes(
        const AhudFunctionBinding& function,
        const std::size_t parameter_index,
        void* const destination,
        const std::size_t size,
        std::span<const std::uint8_t> source) noexcept {
        if (destination == nullptr || parameter_index >= function.offsets.size()) return false;
        const std::size_t offset = function.offsets[parameter_index];
        if (offset > source.size() || size > source.size() - offset ||
            source.size() < function.parms_size) {
            return false;
        }
        std::memcpy(destination, source.data() + offset, size);
        return true;
    }

template <typename Value>
    static bool WriteAhudValue(
        const AhudFunctionBinding& function,
        const std::size_t parameter_index,
        const Value& value,
        std::span<std::uint8_t> destination) noexcept {
        return WriteAhudBytes(
            function, parameter_index, &value, sizeof(value), destination);
    }

template <typename Value>
    static bool ReadAhudValue(
        const AhudFunctionBinding& function,
        const std::size_t parameter_index,
        Value& value,
        std::span<const std::uint8_t> source) noexcept {
        return ReadAhudBytes(
            function, parameter_index, &value, sizeof(value), source);
    }

static bool InvokeAhud(
        const AhudFrameCallContext& context,
        const AhudFunctionBinding& function,
        std::span<std::uint8_t> parameters) noexcept {
        if (parameters.size() < function.parms_size || context.invoker == nullptr) {
            return false;
        }
        try {
            const bool invoked = (*context.invoker)(
                context.hud,
                function.function,
                parameters.data(),
                function.parms_size);
            if (invoked && context.process_event_call_count != nullptr) {
                context.process_event_call_count->fetch_add(
                    1, std::memory_order_relaxed);
            }
            return invoked;
        } catch (...) {
            return false;
        }
    }

static bool EncodeAhudText(
        const BacklaneStringViewV1 text,
        std::vector<wchar_t>& storage,
        NativeUtf16StringHeader& header) {
        constexpr std::size_t kMaximumTextBytes = 16U * 1024U;
        header = {};
        storage.clear();
        if ((text.data == nullptr && text.size != 0) ||
            text.size > kMaximumTextBytes ||
            text.size > static_cast<std::size_t>((std::numeric_limits<int>::max)())) {
            return false;
        }
        if (text.size == 0) return true;
        const int source_size = static_cast<int>(text.size);
        const int count = MultiByteToWideChar(
            CP_UTF8, MB_ERR_INVALID_CHARS, text.data, source_size, nullptr, 0);
        if (count <= 0 || count >= (std::numeric_limits<std::int32_t>::max)()) {
            return false;
        }
        storage.resize(static_cast<std::size_t>(count) + 1U);
        if (MultiByteToWideChar(
                CP_UTF8,
                MB_ERR_INVALID_CHARS,
                text.data,
                source_size,
                storage.data(),
                count) != count) {
            storage.clear();
            return false;
        }
        storage[static_cast<std::size_t>(count)] = L'\0';
        header.data = storage.data();
        header.count = count + 1;
        header.capacity = count + 1;
        return true;
    }

[[nodiscard]] static std::array<float, 4> LinearColor(
        const std::uint32_t color) noexcept {
        constexpr float scale = 1.0F / 255.0F;
        return {
            static_cast<float>(color & 0xFFU) * scale,
            static_cast<float>((color >> 8U) & 0xFFU) * scale,
            static_cast<float>((color >> 16U) & 0xFFU) * scale,
            static_cast<float>((color >> 24U) & 0xFFU) * scale};
    }

static int BACKLANE_CALL AhudProject(
        void* user,
        const double world[3],
        float screen[2],
        double* depth) noexcept {
        const auto* context = static_cast<const AhudFrameCallContext*>(user);
        const auto* function = AhudFunction(context, AhudFunctionKind::Project);
        if (function == nullptr || world == nullptr || screen == nullptr ||
            !std::ranges::all_of(
                std::span(world, 3), [](const double value) { return std::isfinite(value); })) {
            return 0;
        }
        alignas(std::uint64_t) std::array<std::uint8_t, 64> parameters{};
        if (!WriteAhudBytes(
                *function, 0, world, sizeof(double) * 3U, parameters) ||
            !InvokeAhud(*context, *function, parameters)) {
            return 0;
        }
        std::array<double, 3> projected{};
        if (!ReadAhudValue(*function, 2, projected, parameters) ||
            !std::ranges::all_of(
                projected, [](const double value) { return std::isfinite(value); }) ||
            std::abs(projected[0]) > (std::numeric_limits<float>::max)() ||
            std::abs(projected[1]) > (std::numeric_limits<float>::max)()) {
            return 0;
        }
        screen[0] = static_cast<float>(projected[0]);
        screen[1] = static_cast<float>(projected[1]);
        if (depth != nullptr) *depth = projected[2];
        return projected[2] > 0.0 ? 1 : 0;
    }

static int BACKLANE_CALL AhudMeasureText(
        void* user,
        const BacklaneStringViewV1 text,
        const float scale,
        float* width,
        float* height) noexcept {
        const auto* context = static_cast<const AhudFrameCallContext*>(user);
        const auto* function = AhudFunction(context, AhudFunctionKind::GetTextSize);
        if (function == nullptr || width == nullptr || height == nullptr ||
            !std::isfinite(scale) || scale <= 0.0F) {
            return 0;
        }
        try {
            std::vector<wchar_t> storage;
            NativeUtf16StringHeader native_text;
            alignas(std::uint64_t) std::array<std::uint8_t, 64> parameters{};
            if (!EncodeAhudText(text, storage, native_text) ||
                !WriteAhudValue(*function, 0, native_text, parameters) ||
                !WriteAhudValue(*function, 4, scale, parameters) ||
                !InvokeAhud(*context, *function, parameters)) {
                return 0;
            }
            float measured_width{};
            float measured_height{};
            if (!ReadAhudValue(*function, 1, measured_width, parameters) ||
                !ReadAhudValue(*function, 2, measured_height, parameters) ||
                !std::isfinite(measured_width) || !std::isfinite(measured_height) ||
                measured_width < 0.0F || measured_height < 0.0F) {
                return 0;
            }
            *width = measured_width;
            *height = measured_height;
            return 1;
        } catch (...) {
            return 0;
        }
    }

static int BACKLANE_CALL AhudDrawText(
        void* user,
        const BacklaneStringViewV1 text,
        const float x,
        const float y,
        const std::uint32_t color_rgba,
        const float scale) noexcept {
        const auto* context = static_cast<const AhudFrameCallContext*>(user);
        const auto* function = AhudFunction(context, AhudFunctionKind::DrawText);
        if (function == nullptr || !std::isfinite(x) || !std::isfinite(y) ||
            !std::isfinite(scale) || scale <= 0.0F) {
            return 0;
        }
        try {
            std::vector<wchar_t> storage;
            NativeUtf16StringHeader native_text;
            const auto color = LinearColor(color_rgba);
            alignas(std::uint64_t) std::array<std::uint8_t, 64> parameters{};
            if (!EncodeAhudText(text, storage, native_text) ||
                !WriteAhudValue(*function, 0, native_text, parameters) ||
                !WriteAhudValue(*function, 1, color, parameters) ||
                !WriteAhudValue(*function, 2, x, parameters) ||
                !WriteAhudValue(*function, 3, y, parameters) ||
                !WriteAhudValue(*function, 5, scale, parameters)) {
                return 0;
            }
            return InvokeAhud(*context, *function, parameters) ? 1 : 0;
        } catch (...) {
            return 0;
        }
    }

static int BACKLANE_CALL AhudDrawLine(
        void* user,
        const float start_x,
        const float start_y,
        const float end_x,
        const float end_y,
        const std::uint32_t color_rgba,
        const float thickness) noexcept {
        const auto* context = static_cast<const AhudFrameCallContext*>(user);
        const auto* function = AhudFunction(context, AhudFunctionKind::DrawLine);
        const std::array coordinates{start_x, start_y, end_x, end_y, thickness};
        if (function == nullptr || thickness <= 0.0F ||
            !std::ranges::all_of(
                coordinates, [](const float value) { return std::isfinite(value); })) {
            return 0;
        }
        const auto color = LinearColor(color_rgba);
        alignas(std::uint64_t) std::array<std::uint8_t, 64> parameters{};
        if (!WriteAhudValue(*function, 0, start_x, parameters) ||
            !WriteAhudValue(*function, 1, start_y, parameters) ||
            !WriteAhudValue(*function, 2, end_x, parameters) ||
            !WriteAhudValue(*function, 3, end_y, parameters) ||
            !WriteAhudValue(*function, 4, color, parameters) ||
            !WriteAhudValue(*function, 5, thickness, parameters)) {
            return 0;
        }
        return InvokeAhud(*context, *function, parameters) ? 1 : 0;
    }

static int BACKLANE_CALL AhudDrawRect(
        void* user,
        const float x,
        const float y,
        const float width,
        const float height,
        const std::uint32_t color_rgba) noexcept {
        const auto* context = static_cast<const AhudFrameCallContext*>(user);
        const auto* function = AhudFunction(context, AhudFunctionKind::DrawRect);
        const std::array values{x, y, width, height};
        if (function == nullptr || width < 0.0F || height < 0.0F ||
            !std::ranges::all_of(
                values, [](const float value) { return std::isfinite(value); })) {
            return 0;
        }
        const auto color = LinearColor(color_rgba);
        alignas(std::uint64_t) std::array<std::uint8_t, 64> parameters{};
        if (!WriteAhudValue(*function, 0, color, parameters) ||
            !WriteAhudValue(*function, 1, x, parameters) ||
            !WriteAhudValue(*function, 2, y, parameters) ||
            !WriteAhudValue(*function, 3, width, parameters) ||
            !WriteAhudValue(*function, 4, height, parameters)) {
            return 0;
        }
        return InvokeAhud(*context, *function, parameters) ? 1 : 0;
    }

BacklaneStatusV1 ResolveNameId(
        std::uint32_t name_id, char* destination, std::size_t* size) noexcept {
        std::scoped_lock lock(mutex);
        if (!ServiceAvailableForPublication(BACKLANE_UE5_NAMES_SERVICE_V1_ID)) {
            return Status(BACKLANE_STATUS_V1_UNAVAILABLE, "UE5 names service is unavailable");
        }
        return ResolveNameIdLocked(name_id, destination, size);
    }

static BacklaneStatusV1 BACKLANE_CALL ResolveName(
        void* user, std::uint32_t name_id, char* destination, std::size_t* size) noexcept {
        return static_cast<State*>(user)->ResolveNameId(name_id, destination, size);
    }

BacklaneStatusV1 FindNameId(const std::string_view name, std::uint32_t& name_id) noexcept {
        std::scoped_lock lock(mutex);
        if (!ServiceAvailableForPublication(BACKLANE_UE5_NAMES_SERVICE_V1_ID)) {
            return Status(BACKLANE_STATUS_V1_UNAVAILABLE, "UE5 names service is unavailable");
        }
        return FindNameIdLocked(name, name_id);
    }

static BacklaneStatusV1 BACKLANE_CALL FindName(
        void* user, const BacklaneStringViewV1 name, std::uint32_t* name_id) noexcept {
        if (name_id == nullptr || name.data == nullptr || name.size == 0) {
            return Status(BACKLANE_STATUS_V1_INVALID_ARGUMENT, "name is invalid");
        }
        *name_id = 0;
        return static_cast<State*>(user)->FindNameId(
            std::string_view(name.data, name.size), *name_id);
    }

struct AssetFunction { std::uintptr_t receiver{}, function{}; };

struct AssetParameter { const char* name; const char* type; std::size_t offset, size; };

struct AssetTextEntry { std::string key, source; };

struct AssetTable {
        Ue5AssetName id;
        bool load_requested{}, keys_requested{}, failed{};
        std::chrono::steady_clock::time_point started{};
        Ue5AssetArray keys;
        std::int32_t cursor{};
        std::uintptr_t free_memory{};
        std::uintptr_t object{};
        std::shared_ptr<const SymbolMemory> memory;
        std::vector<AssetTextEntry> entries;
        std::shared_ptr<const std::vector<AssetTextEntry>> snapshot;
        ~AssetTable() {
            // All remaining strings are ours, including cancellation during load.
            if (memory) FreeUe5AssetStrings(free_memory, keys, cursor, *memory);
        }
    };

std::map<std::string, Ue5AssetRegistryBinding, std::less<>> asset_classes;

std::map<std::string, std::shared_ptr<AssetTable>, std::less<>> asset_tables;

std::map<std::wstring, AssetFunction, std::less<>> asset_functions;

std::int32_t asset_load_uuid{0x416E0000};

bool asset_preparation_active{};

struct AssetPreparationGuard {
        bool& active;
        explicit AssetPreparationGuard(bool& value) : active(value) { active = true; }
        ~AssetPreparationGuard() { active = false; }
    };

bool AssetFunctionLocked(const wchar_t* path, std::uint16_t size, std::uint16_t returned,
                             std::initializer_list<AssetParameter> params, AssetFunction& out) {
        if (const auto found = asset_functions.find(path); found != asset_functions.end()) {
            out = found->second;
            return true;
        }
        AssetFunction binding;
        std::uintptr_t owner{};
        std::uint8_t count{};
        std::uint16_t actual_size{}, actual_return{};
        if (!FindExactObjectLocked(path, binding.function) ||
            !ReadPointerAt(*memory, binding.function, Layout(profile, "object.outer"), owner) ||
            !ReadPointerAt(*memory, owner, Layout(profile, "uclass.classDefaultObject"), binding.receiver) ||
            !binding.receiver ||
            !ReadValue(*memory, binding.function + Layout(profile, "ufunction.numParms"), count) ||
            !ReadValue(*memory, binding.function + Layout(profile, "ufunction.parmsSize"), actual_size) ||
            !ReadValue(*memory, binding.function + Layout(profile, "ufunction.returnValueOffset"), actual_return) ||
            count != params.size() || actual_size != size || actual_return != returned) return false;
        for (const auto& param : params) {
            ReflectedPropertyInfo field;
            if (!FindReflectedPropertyLocked(binding.function, param.name, field, false) ||
                field.type != param.type || field.array_dim != 1 ||
                field.offset != static_cast<std::int32_t>(param.offset) ||
                field.element_size != static_cast<std::int32_t>(param.size)) return false;
        }
        asset_functions.emplace(path, binding);
        out = binding;
        return true;
    }

bool AssetInvoke(std::unique_lock<std::timed_mutex>& lock, const AssetFunction& function,
                     void* parameters, std::size_t size) {
        // The ProcessEvent hook may invoke plugin subscribers which call back
        // into this adapter. Never retain its mutex across that boundary.
        lock.unlock();
        const bool result = InvokeProcessEventGuarded(process_event_invoker, function.receiver,
                                                     function.function, parameters, size);
        lock.lock();
        return result;
    }

static bool AssetPathArgument(BacklaneStringViewV1 path) {
        return path.data && path.size > 1 && path.size <= 512 && path.data[0] == '/' &&
            !std::memchr(path.data, '\0', path.size) &&
            std::string_view(path.data, path.size).find(':') == std::string_view::npos;
    }

BacklaneStatusV1 PrepareAssetClass(BacklaneStringViewV1 path) noexcept {
        try {
            if (!AssetPathArgument(path)) return Status(BACKLANE_STATUS_V1_INVALID_ARGUMENT);
            if (GetCurrentThreadId() != game_thread_id.load(std::memory_order_acquire))
                return Status(BACKLANE_STATUS_V1_UNAVAILABLE, "asset preparation requires Game");
            std::unique_lock lock(mutex);
            if (!SemanticServicesRunning() || !ServiceAvailableForPublication(BACKLANE_UE5_ASSETS_SERVICE_V1_ID))
                return Status(BACKLANE_STATUS_V1_UNAVAILABLE);
            const std::string key(path.data, path.size);
            if (asset_classes.contains(key)) return Status(BACKLANE_STATUS_V1_OK);
            if (asset_preparation_active) return Status(BACKLANE_STATUS_V1_UNAVAILABLE);
            AssetPreparationGuard preparation(asset_preparation_active);
            if (asset_classes.size() >= 32) return Status(BACKLANE_STATUS_V1_FAILED, "asset base limit reached");
            std::wstring wide;
            std::uintptr_t base{}, outer{};
            Ue5AssetRegistryBinding binding;
            if (!DecodeExactObjectPath(path, wide) || !FindExactObjectLocked(wide.c_str(), base) ||
                !ReadPointerAt(*memory, base, Layout(profile, "object.outer"), outer) ||
                !ReadValue(*memory, base + Layout(profile, "object.nameOffset"), binding.base_class.asset) ||
                !ReadValue(*memory, outer + Layout(profile, "object.nameOffset"), binding.base_class.package))
                return Status(BACKLANE_STATUS_V1_NOT_FOUND, "asset base class is not loaded");
            std::uintptr_t class_type{};
            std::string type;
            if (!ReadPointerAt(*memory, base, Layout(profile, "object.class"), class_type) ||
                !ReadReflectedObjectNameLocked(class_type, type) ||
                (type != "Class" && type != "BlueprintGeneratedClass"))
                return Status(BACKLANE_STATUS_V1_INVALID_ARGUMENT, "asset base is not a class");
            struct RegistryResult { std::uintptr_t object{}, interface_pointer{}; } result;
            AssetFunction get_registry;
            if (!AssetFunctionLocked(L"/Script/AssetRegistry.AssetRegistryHelpers.GetAssetRegistry",
                    sizeof(result), 0, {{"ReturnValue", "InterfaceProperty", 0, sizeof(result)}}, get_registry) ||
                !AssetInvoke(lock, get_registry, &result, sizeof(result)) || !result.interface_pointer)
                return Status(BACKLANE_STATUS_V1_UNAVAILABLE, "asset registry is not ready");
            binding.registry = result.interface_pointer;
            binding.get_derived = Symbol(kUe5DerivedClassesSymbol)->address;
            binding.free_memory = Symbol(kUe5MemoryFreeSymbol)->address;
            std::uintptr_t vtable{}, method{};
            if (!ReadValue(*memory, binding.registry, vtable) ||
                !ReadValue(*memory, vtable + Layout(profile, "assets.derivedClassesVtableSlot"), method) ||
                method != binding.get_derived)
                return Status(BACKLANE_STATUS_V1_FAILED, "asset registry native entry differs from Profile");
            asset_classes.emplace(key, binding);
            return Status(BACKLANE_STATUS_V1_OK);
        } catch (...) { return Status(BACKLANE_STATUS_V1_FAILED, "asset class preparation failed"); }
    }

BacklaneStatusV1 EnumerateAssetClasses(BacklaneStringViewV1 path,
        BacklaneUe5AssetClassVisitorV1 visitor, void* visitor_user) noexcept {
        try {
            if (!visitor || !AssetPathArgument(path)) return Status(BACKLANE_STATUS_V1_INVALID_ARGUMENT);
            if (GetCurrentThreadId() == game_thread_id.load(std::memory_order_acquire))
                return Status(BACKLANE_STATUS_V1_UNAVAILABLE, "asset enumeration requires Worker");
            Ue5AssetRegistryBinding binding;
            Ue5AssetNamePool pool;
            {
                std::scoped_lock lock(mutex);
                if (!SemanticServicesRunning() || !ServiceAvailableForPublication(BACKLANE_UE5_ASSETS_SERVICE_V1_ID))
                    return Status(BACKLANE_STATUS_V1_UNAVAILABLE);
                const auto found = asset_classes.find(std::string_view(path.data, path.size));
                if (found == asset_classes.end()) return Status(BACKLANE_STATUS_V1_UNAVAILABLE, "asset base is not prepared");
                binding = found->second;
                pool = {Symbol("ue5.FNamePool")->address + Layout(profile, "names.blocksOffset"),
                    static_cast<std::uint32_t>(Layout(profile, "names.blockBits")),
                    static_cast<std::uint32_t>(Layout(profile, "names.entryStride")),
                    static_cast<std::uint32_t>(Layout(profile, "names.headerLengthShift"))};
            }
            // Do not hold State::mutex while the engine queries its registry or
            // while resolving thousands of immutable FName entries.
            std::vector<Ue5AssetPath> names;
            if (!QueryUe5DerivedClasses(binding, *memory, names))
                return Status(BACKLANE_STATUS_V1_FAILED, "asset registry query failed");
            for (const auto& name : names) {
                if (!started.load(std::memory_order_acquire)) return Status(BACKLANE_STATUS_V1_CANCELLED);
                auto package = ReadUe5AssetName(pool, *memory, name.package);
                auto asset = ReadUe5AssetName(pool, *memory, name.asset);
                if (package.empty() || asset.empty()) return Status(BACKLANE_STATUS_V1_FAILED, "asset path decode failed");
                if (package.starts_with("/Script/") || !asset.ends_with("_C")) continue;
                auto value = package + "." + asset;
                if (!visitor(visitor_user, {value.data(), value.size()})) return Status(BACKLANE_STATUS_V1_CANCELLED);
            }
            return Status(BACKLANE_STATUS_V1_OK);
        } catch (...) { return Status(BACKLANE_STATUS_V1_FAILED, "asset enumeration failed"); }
    }

struct AssetSoftPath { Ue5AssetPath path; Ue5AssetArray subpath; };

struct AssetSoftReference { std::uint64_t weak{}; AssetSoftPath path; };

struct AssetLatentInfo { std::int32_t linkage{-1}, uuid{}; Ue5AssetName function; std::uintptr_t target{}; };

static_assert(sizeof(AssetSoftReference) == 40 && sizeof(AssetLatentInfo) == 24);

bool StartAssetTableLoadLocked(std::unique_lock<std::timed_mutex>& lock,
                                   const std::wstring& path, AssetTable& table) {
        struct NameParameters { Ue5AssetArray input; Ue5AssetName result; } name;
        struct PathParameters { Ue5AssetArray input; AssetSoftPath result; } soft;
        struct LoadParameters {
            std::uintptr_t world{}; AssetSoftReference asset;
            std::array<std::uint8_t, 16> callback{}; AssetLatentInfo latent;
        } load;
        static_assert(sizeof(LoadParameters) == 88);
        AssetFunction name_function, path_function, load_function;
        if (!AssetFunctionLocked(L"/Script/Engine.KismetStringLibrary.Conv_StringToName", sizeof(name),
                offsetof(NameParameters, result), {{"InString", "StrProperty", 0, sizeof(name.input)},
                {"ReturnValue", "NameProperty", offsetof(NameParameters, result), sizeof(name.result)}}, name_function) ||
            !AssetFunctionLocked(L"/Script/Engine.KismetSystemLibrary.MakeSoftObjectPath", sizeof(soft),
                offsetof(PathParameters, result), {{"PathString", "StrProperty", 0, sizeof(soft.input)},
                {"ReturnValue", "StructProperty", offsetof(PathParameters, result), sizeof(soft.result)}}, path_function) ||
            !AssetFunctionLocked(L"/Script/Engine.KismetSystemLibrary.LoadAsset", sizeof(load), 65535,
                {{"WorldContextObject", "ObjectProperty", offsetof(LoadParameters, world), sizeof(load.world)},
                 {"Asset", "SoftObjectProperty", offsetof(LoadParameters, asset), sizeof(load.asset)},
                 {"OnLoaded", "DelegateProperty", offsetof(LoadParameters, callback), sizeof(load.callback)},
                 {"LatentInfo", "StructProperty", offsetof(LoadParameters, latent), sizeof(load.latent)}}, load_function)) return false;
        name.input = soft.input = {reinterpret_cast<std::uintptr_t>(path.c_str()),
                                  static_cast<std::int32_t>(path.size() + 1), static_cast<std::int32_t>(path.size() + 1)};
        struct ReleaseSubpath {
            std::uintptr_t free_memory;
            AssetSoftPath& value;
            ~ReleaseSubpath() { FreeUe5AssetMemory(free_memory, value.subpath.data); }
        } release_subpath{table.free_memory, soft.result};
        if (!AssetInvoke(lock, name_function, &name, sizeof(name)) ||
            !AssetInvoke(lock, path_function, &soft, sizeof(soft))) return false;
        table.id = name.result;
        // A top-level asset cannot contain a subobject string. Release even a
        // rejected result rather than retaining an engine allocation.
        if (soft.result.subpath.data) return false;
        load.world = world_pointer;
        load.asset.path = soft.result;
        load.latent.uuid = ++asset_load_uuid;
        load.latent.target = load_function.receiver;
        // No callback into the adapter/plugin survives this call. The engine
        // owns the latent action and its CDO callback target, including shutdown.
        if (!AssetInvoke(lock, load_function, &load, sizeof(load))) return false;
        table.load_requested = true;
        table.started = std::chrono::steady_clock::now();
        return true;
    }

BacklaneStatusV1 PrepareAssetStringTable(BacklaneStringViewV1 path) noexcept {
        try {
            if (!AssetPathArgument(path)) return Status(BACKLANE_STATUS_V1_INVALID_ARGUMENT);
            if (GetCurrentThreadId() != game_thread_id.load(std::memory_order_acquire))
                return Status(BACKLANE_STATUS_V1_UNAVAILABLE, "string table preparation requires Game");
            std::unique_lock lock(mutex);
            if (!SemanticServicesRunning() || !ServiceAvailableForPublication(BACKLANE_UE5_ASSETS_SERVICE_V1_ID) || !world_pointer)
                return Status(BACKLANE_STATUS_V1_UNAVAILABLE);
            if (asset_preparation_active) return Status(BACKLANE_STATUS_V1_UNAVAILABLE);
            AssetPreparationGuard preparation(asset_preparation_active);
            const std::string key(path.data, path.size);
            auto found = asset_tables.find(key);
            if (found != asset_tables.end() && found->second->failed) {
                asset_tables.erase(found);
                found = asset_tables.end();
            }
            if (found == asset_tables.end()) {
                if (asset_tables.size() >= 16) return Status(BACKLANE_STATUS_V1_FAILED, "string table limit reached");
                auto table = std::make_shared<AssetTable>();
                table->free_memory = Symbol(kUe5MemoryFreeSymbol)->address;
                table->memory = memory;
                found = asset_tables.emplace(key, std::move(table)).first;
            }
            auto& table = *found->second;
            if (table.snapshot) return Status(BACKLANE_STATUS_V1_OK);
            std::wstring wide;
            if (!DecodeExactObjectPath(path, wide)) return Status(BACKLANE_STATUS_V1_INVALID_ARGUMENT);
            if (!table.load_requested) {
                if (!StartAssetTableLoadLocked(lock, wide, table)) {
                    table.failed = true;
                    return Status(BACKLANE_STATUS_V1_FAILED, "string table async load unavailable");
                }
                return Status(BACKLANE_STATUS_V1_UNAVAILABLE, "string table loading");
            }
            if (!table.keys_requested) {
                std::uintptr_t object{}, type_object{};
                std::string type;
                if (!FindExactObjectLocked(wide.c_str(), object)) {
                    if (std::chrono::steady_clock::now() - table.started > std::chrono::seconds(30)) {
                        table.failed = true;
                        return Status(BACKLANE_STATUS_V1_FAILED, "string table async load timed out");
                    }
                    return Status(BACKLANE_STATUS_V1_UNAVAILABLE, "string table loading");
                }
                if (!ReadPointerAt(*memory, object, Layout(profile, "object.class"), type_object) ||
                    !ReadReflectedObjectNameLocked(type_object, type) || type != "StringTable") {
                    table.failed = true;
                    return Status(BACKLANE_STATUS_V1_FAILED, "asset is not a StringTable");
                }
                table.object = object;
                struct Parameters { Ue5AssetName id; Ue5AssetArray result; } params{table.id};
                AssetFunction function;
                if (!AssetFunctionLocked(L"/Script/Engine.KismetStringTableLibrary.GetKeysFromStringTable",
                        sizeof(params), offsetof(Parameters, result), {{"TableID", "NameProperty", 0, sizeof(params.id)},
                        {"ReturnValue", "ArrayProperty", offsetof(Parameters, result), sizeof(params.result)}}, function)) {
                    table.failed = true;
                    return Status(BACKLANE_STATUS_V1_FAILED, "string table key query unavailable");
                }
                const bool invoked = AssetInvoke(lock, function, &params, sizeof(params));
                table.keys = params.result;
                if (!invoked) {
                    table.failed = true;
                    return Status(BACKLANE_STATUS_V1_FAILED, "string table key query failed");
                }
                table.keys_requested = true;
                if (table.keys.count <= 0 || table.keys.count > 65536 || table.keys.capacity < table.keys.count ||
                    table.keys.capacity > 65536 || !table.keys.data) {
                    table.failed = true;
                    return Status(BACKLANE_STATUS_V1_FAILED, "string table keys are empty or invalid");
                }
                table.entries.reserve(static_cast<std::size_t>(table.keys.count));
                return Status(BACKLANE_STATUS_V1_UNAVAILABLE, "string table copying");
            }
            // The async loader does not retain the asset for our multi-frame
            // copy. If GC unloads it, discard this attempt instead of publishing
            // missing strings as a complete table. Never dereference the saved object.
            std::uintptr_t current_object{};
            if (!FindExactObjectLocked(wide.c_str(), current_object) || current_object != table.object) {
                table.failed = true;
                return Status(BACKLANE_STATUS_V1_FAILED, "string table unloaded during copy");
            }
            struct EntryParameters { Ue5AssetName id; Ue5AssetArray key, result; } entry{table.id};
            AssetFunction function;
            if (!AssetFunctionLocked(L"/Script/Engine.KismetStringTableLibrary.GetTableEntrySourceString",
                    sizeof(entry), offsetof(EntryParameters, result), {{"TableID", "NameProperty", 0, sizeof(entry.id)},
                    {"Key", "StrProperty", offsetof(EntryParameters, key), sizeof(entry.key)},
                    {"ReturnValue", "StrProperty", offsetof(EntryParameters, result), sizeof(entry.result)}}, function)) {
                table.failed = true;
                return Status(BACKLANE_STATUS_V1_FAILED, "string table source query unavailable");
            }
            const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(1);
            for (unsigned step = 0; table.cursor < table.keys.count && step < 8; ++step) {
                if (!ReadValue(*memory, table.keys.data + static_cast<std::size_t>(table.cursor) * sizeof(Ue5AssetArray), entry.key)) {
                    table.failed = true;
                    return Status(BACKLANE_STATUS_V1_FAILED, "string table key is unreadable");
                }
                entry.result = {};
                struct ReleaseResult {
                    std::uintptr_t free_memory;
                    Ue5AssetArray& string;
                    ~ReleaseResult() { FreeUe5AssetMemory(free_memory, string.data); }
                } release_result{table.free_memory, entry.result};
                const auto string_key = ReadUe5AssetString(entry.key, *memory);
                // StringTable assets can contain an empty key/source pair.
                // A decoded empty FString is valid; only a failed read aborts.
                if (!string_key) {
                    table.failed = true;
                    return Status(BACKLANE_STATUS_V1_FAILED, "string table key is invalid");
                }
                if (!AssetInvoke(lock, function, &entry, sizeof(entry))) {
                    table.failed = true;
                    return Status(BACKLANE_STATUS_V1_FAILED, "string table entry query failed");
                }
                const auto source = ReadUe5AssetString(entry.result, *memory);
                if (!source) {
                    table.failed = true;
                    return Status(BACKLANE_STATUS_V1_FAILED, "string table source is unreadable");
                }
                table.entries.push_back({*string_key, *source});
                FreeUe5AssetMemory(table.free_memory, entry.key.data);
                ++table.cursor;
                if (std::chrono::steady_clock::now() >= deadline) break;
            }
            if (table.cursor != table.keys.count) return Status(BACKLANE_STATUS_V1_UNAVAILABLE, "string table copying");
            table.snapshot = std::make_shared<const std::vector<AssetTextEntry>>(std::move(table.entries));
            FreeUe5AssetMemory(table.free_memory, table.keys.data);
            table.keys = {};
            return Status(BACKLANE_STATUS_V1_OK);
        } catch (...) { return Status(BACKLANE_STATUS_V1_FAILED, "string table preparation failed"); }
    }

BacklaneStatusV1 EnumerateAssetStringTable(BacklaneStringViewV1 path,
        BacklaneUe5StringTableVisitorV1 visitor, void* visitor_user) noexcept {
        try {
            if (!visitor || !AssetPathArgument(path)) return Status(BACKLANE_STATUS_V1_INVALID_ARGUMENT);
            if (GetCurrentThreadId() == game_thread_id.load(std::memory_order_acquire))
                return Status(BACKLANE_STATUS_V1_UNAVAILABLE, "string table enumeration requires Worker");
            std::shared_ptr<const std::vector<AssetTextEntry>> snapshot;
            {
                std::scoped_lock lock(mutex);
                if (!SemanticServicesRunning()) return Status(BACKLANE_STATUS_V1_UNAVAILABLE);
                const auto found = asset_tables.find(std::string_view(path.data, path.size));
                if (found == asset_tables.end() || !found->second->snapshot)
                    return Status(BACKLANE_STATUS_V1_UNAVAILABLE, "string table is not prepared");
                snapshot = found->second->snapshot;
            }
            for (const auto& entry : *snapshot) {
                if (!started.load(std::memory_order_acquire) || !visitor(visitor_user,
                        {entry.key.data(), entry.key.size()}, {entry.source.data(), entry.source.size()}))
                    return Status(BACKLANE_STATUS_V1_CANCELLED);
            }
            return Status(BACKLANE_STATUS_V1_OK);
        } catch (...) { return Status(BACKLANE_STATUS_V1_FAILED, "string table enumeration failed"); }
    }

static BacklaneStatusV1 BACKLANE_CALL ResolveFText(
        void* user, const std::uintptr_t address, char* destination,
        std::size_t* size) noexcept {
        return static_cast<State*>(user)->ResolveFTextAddress(address, destination, size);
    }

static std::uint64_t BACKLANE_CALL ObjectGeneration(void* user) noexcept {
        auto& state = *static_cast<State*>(user);
        std::scoped_lock lock(state.mutex);
        return state.ServiceAvailableForPublication(BACKLANE_UE5_OBJECTS_SERVICE_V1_ID)
            ? state.object_generation
            : 0;
    }

static std::uint32_t BACKLANE_CALL ObjectCount(void* user) noexcept {
        auto& state = *static_cast<State*>(user);
        std::scoped_lock lock(state.mutex);
        return state.ServiceAvailableForPublication(BACKLANE_UE5_OBJECTS_SERVICE_V1_ID)
            ? state.object_registry.count
            : 0;
    }

static BacklaneStatusV1 ObjectSnapshotLocked(
        State& state, std::uint32_t index, const std::uint32_t* expected_serial,
        BacklaneUe5ObjectSnapshotV1* snapshot) noexcept {
        if (snapshot == nullptr || snapshot->struct_size < sizeof(*snapshot)) {
            return Status(BACKLANE_STATUS_V1_INVALID_ARGUMENT);
        }
        if (!state.ServiceAvailableForPublication(BACKLANE_UE5_OBJECTS_SERVICE_V1_ID)) {
            return Status(BACKLANE_STATUS_V1_UNAVAILABLE, "UE5 objects service is unavailable");
        }
        if (expected_serial == nullptr && index >= state.object_registry.count &&
            state.game_thread_id.load(std::memory_order_acquire) == GetCurrentThreadId()) {
            // A synchronous engine call may append UObjects after this tick's
            // snapshot. Resolve its returned object without waiting for another tick.
            state.RefreshObjects();
        }
        if (state.object_registry.items == 0) {
            return Status(BACKLANE_STATUS_V1_UNAVAILABLE, "object registry is unavailable");
        }
        if (index >= state.object_registry.count) {
            return Status(BACKLANE_STATUS_V1_NOT_FOUND, "object index is not found");
        }
        std::uintptr_t object{};
        std::uint32_t serial{};
        if (!ReadObjectSlot(
                *state.memory, state.object_registry, index, object, serial)) {
            return Status(BACKLANE_STATUS_V1_NOT_FOUND, "object slot is unreadable");
        }
        if (expected_serial != nullptr && serial != *expected_serial) {
            return Status(BACKLANE_STATUS_V1_NOT_FOUND, "stale object serial");
        }
        if (object == 0) {
            return Status(BACKLANE_STATUS_V1_NOT_FOUND, "object slot is empty");
        }
        std::uint32_t name_id{};
        std::uintptr_t name_address{};
        if (AddAddress(object, Layout(state.profile, "object.nameOffset"), name_address)) {
            static_cast<void>(ReadValue(*state.memory, name_address, name_id));
        }
        snapshot->reserved = 0;
        snapshot->handle = {EncodeObjectHandle(index, serial), state.object_generation};
        snapshot->name_id = name_id;
        snapshot->flags = 0;
        return Status(BACKLANE_STATUS_V1_OK);
    }

static BacklaneStatusV1 BACKLANE_CALL ObjectSnapshot(
        void* user, std::uint32_t index, BacklaneUe5ObjectSnapshotV1* snapshot) noexcept {
        auto& state = *static_cast<State*>(user);
        std::scoped_lock lock(state.mutex);
        return ObjectSnapshotLocked(state, index, nullptr, snapshot);
    }

static BacklaneStatusV1 BACKLANE_CALL ObjectSnapshotByHandle(
        void* user, BacklaneGenerationHandleV1 handle,
        BacklaneUe5ObjectSnapshotV1* snapshot) noexcept {
        if (snapshot == nullptr || snapshot->struct_size < sizeof(*snapshot)) {
            return Status(BACKLANE_STATUS_V1_INVALID_ARGUMENT);
        }
        auto& state = *static_cast<State*>(user);
        std::scoped_lock lock(state.mutex);
        if (!state.ServiceAvailableForPublication(BACKLANE_UE5_OBJECTS_SERVICE_V1_ID)) {
            return Status(BACKLANE_STATUS_V1_UNAVAILABLE, "UE5 objects service is unavailable");
        }
        if (handle.generation != state.object_generation) {
            return Status(BACKLANE_STATUS_V1_NOT_FOUND, "stale object registry generation");
        }
        const auto encoded_index = static_cast<std::uint32_t>(handle.id);
        if (encoded_index == 0) {
            return Status(BACKLANE_STATUS_V1_NOT_FOUND, "object handle is invalid");
        }
        const std::uint32_t index = encoded_index - 1U;
        const std::uint32_t serial = static_cast<std::uint32_t>(handle.id >> 32U);
        return ObjectSnapshotLocked(state, index, &serial, snapshot);
    }

static BacklaneStatusV1 BACKLANE_CALL FindExactObject(
        void* user,
        const BacklaneStringViewV1 path,
        BacklaneGenerationHandleV1* handle) noexcept {
        if (handle == nullptr) return Status(BACKLANE_STATUS_V1_INVALID_ARGUMENT);
        *handle = {};
        try {
            std::wstring decoded;
            if (!DecodeExactObjectPath(path, decoded)) {
                return Status(
                    BACKLANE_STATUS_V1_INVALID_ARGUMENT,
                    "exact object path must be non-empty UTF-8 without NUL bytes");
            }

            auto& state = *static_cast<State*>(user);
            const DWORD expected = state.game_thread_id.load(std::memory_order_acquire);
            if (expected == 0 || expected != GetCurrentThreadId()) {
                return Status(
                    BACKLANE_STATUS_V1_CONFLICT,
                    "exact object lookup requires the Game thread");
            }

            Ue5Adapter::ObjectLookup lookup;
            {
                std::scoped_lock lock(state.mutex);
                if (!state.ServiceAvailableForPublication(
                        BACKLANE_UE5_OBJECTS_SERVICE_V1_ID) ||
                    !state.ObjectFindAvailable()) {
                    return Status(
                        BACKLANE_STATUS_V1_UNAVAILABLE,
                        "exact object lookup is unavailable for the active Profile");
                }
                lookup = state.object_lookup;
            }

            const std::uintptr_t object = lookup(decoded.c_str());
            if (object == 0) {
                return Status(BACKLANE_STATUS_V1_NOT_FOUND, "exact object is not loaded");
            }

            std::scoped_lock lock(state.mutex);
            if (!state.ServiceAvailableForPublication(
                    BACKLANE_UE5_OBJECTS_SERVICE_V1_ID) ||
                !state.ObjectFindAvailable() || state.object_registry.items == 0) {
                return Status(
                    BACKLANE_STATUS_V1_UNAVAILABLE,
                    "object registry changed during exact lookup");
            }
            std::uintptr_t index_address{};
            std::int32_t internal_index{-1};
            if (!AddAddress(
                    object,
                    Layout(state.profile, "object.internalIndex"),
                    index_address) ||
                !ReadValue(*state.memory, index_address, internal_index) ||
                internal_index < 0) {
                return Status(
                    BACKLANE_STATUS_V1_NOT_FOUND,
                    "exact object has no valid registry index");
            }
            const auto index = static_cast<std::uint32_t>(internal_index);
            if (index >= state.object_registry.count) state.RefreshObjects();
            std::uintptr_t slot_object{};
            std::uint32_t serial{};
            if (!ReadObjectSlot(
                    *state.memory,
                    state.object_registry,
                    index,
                    slot_object,
                    serial) ||
                slot_object != object) {
                return Status(
                    BACKLANE_STATUS_V1_NOT_FOUND,
                    "exact object registry identity changed");
            }
            *handle = {EncodeObjectHandle(index, serial), state.object_generation};
            return Status(BACKLANE_STATUS_V1_OK);
        } catch (...) {
            return Status(BACKLANE_STATUS_V1_FAILED, "exact object lookup failed");
        }
    }

static BacklaneStatusV1 BACKLANE_CALL CurrentWorld(
        void* user, BacklaneGenerationHandleV1* handle) noexcept {
        if (handle == nullptr) return Status(BACKLANE_STATUS_V1_INVALID_ARGUMENT);
        auto& state = *static_cast<State*>(user);
        std::scoped_lock lock(state.mutex);
        if (!state.ServiceAvailableForPublication(BACKLANE_UE5_WORLD_SERVICE_V1_ID)) {
            return Status(BACKLANE_STATUS_V1_UNAVAILABLE, "UE5 world service is unavailable");
        }
        if (state.world_pointer == 0) return Status(BACKLANE_STATUS_V1_UNAVAILABLE);
        *handle = {1, state.world_generation};
        return Status(BACKLANE_STATUS_V1_OK);
    }

static BacklaneStatusV1 BACKLANE_CALL WorldSnapshot(
        void* user, BacklaneGenerationHandleV1 handle,
        BacklaneUe5WorldSnapshotV1* snapshot) noexcept {
        if (snapshot == nullptr || snapshot->struct_size < sizeof(*snapshot)) {
            return Status(BACKLANE_STATUS_V1_INVALID_ARGUMENT);
        }
        auto& state = *static_cast<State*>(user);
        std::scoped_lock lock(state.mutex);
        if (!state.ServiceAvailableForPublication(BACKLANE_UE5_WORLD_SERVICE_V1_ID)) {
            return Status(BACKLANE_STATUS_V1_UNAVAILABLE, "UE5 world service is unavailable");
        }
        if (state.world_pointer == 0 || handle.id != 1 ||
            handle.generation != state.world_generation) {
            return Status(BACKLANE_STATUS_V1_NOT_FOUND, "stale world handle");
        }
        snapshot->reserved = 0;
        snapshot->handle = handle;
        snapshot->change_sequence = state.world_change_sequence;
        snapshot->name_id = state.world_name_id;
        snapshot->flags = 0;
        if (!state.world_name_layout_available) {
            return Status(
                BACKLANE_STATUS_V1_OK,
                "world.nameOffset and object.nameOffset are unavailable");
        }
        return state.world_name_readable
            ? Status(BACKLANE_STATUS_V1_OK)
            : Status(BACKLANE_STATUS_V1_OK, "world name is unreadable");
    }

[[nodiscard]] bool ResolveStreamingCompletionLocked() noexcept {
        if (streaming_completion_binding.resolved) return streaming_completion_binding.available;
        streaming_completion_binding.resolved = true;
        try {
            std::uintptr_t function{};
            if (!FindExactObjectLocked(
                    L"/Script/Engine.WorldPartitionSubsystem.IsAllStreamingCompleted", function)) {
                return false;
            }
            std::uint16_t parms_size{};
            std::uint16_t return_value_offset{};
            if (!ReadValue(*memory, function + Layout(profile, "ufunction.parmsSize"), parms_size) ||
                !ReadValue(
                    *memory, function + Layout(profile, "ufunction.returnValueOffset"),
                    return_value_offset) ||
                parms_size != sizeof(std::uint8_t) ||
                return_value_offset != 0 || !process_event_invoker) {
                return false;
            }
            std::uintptr_t subsystem{};
            for (std::uint32_t index = 0; index < object_registry.count; ++index) {
                std::uintptr_t candidate{};
                std::uint32_t serial{};
                if (!ReadObjectSlot(*memory, object_registry, index, candidate, serial) ||
                    candidate == 0) {
                    continue;
                }
                std::uintptr_t class_object{};
                std::string class_name;
                if (!ReadPointerAt(
                        *memory, candidate, Layout(profile, "object.class"), class_object) ||
                    !ReadReflectedObjectNameLocked(class_object, class_name) ||
                    class_name != "WorldPartitionSubsystem") {
                    continue;
                }
                subsystem = candidate;
                break;
            }
            if (subsystem == 0) return false;
            streaming_completion_binding.subsystem = subsystem;
            streaming_completion_binding.function = function;
            streaming_completion_binding.parms_size = parms_size;
            streaming_completion_binding.return_value_offset = return_value_offset;
            streaming_completion_binding.available = true;
            return true;
        } catch (...) {
            return false;
        }
    }

[[nodiscard]] bool StreamingCompletionPendingLocked() noexcept {
        if (!ResolveStreamingCompletionLocked()) return false;
        std::uint8_t parameters[sizeof(std::uint8_t)]{};
        if (!InvokeProcessEventGuarded(
                process_event_invoker, streaming_completion_binding.subsystem,
                streaming_completion_binding.function, parameters,
                streaming_completion_binding.parms_size)) {
            return false;
        }
        return parameters[streaming_completion_binding.return_value_offset] == 0;
    }

[[nodiscard]] BacklaneStatusV1 ArmStreamingOverride(
        const std::array<double, 3>& position,
        const std::array<double, 3>& rotation,
        bool redirect_rotation,
        std::chrono::milliseconds duration) noexcept {
        if (!std::ranges::all_of(
                position, [](double value) { return std::isfinite(value); })) {
            return Status(BACKLANE_STATUS_V1_INVALID_ARGUMENT,
                          "streaming override position is not finite");
        }
        if (!SemanticFeatureRunning("ue5.streaming-source")) {
            return Status(BACKLANE_STATUS_V1_UNAVAILABLE,
                          "streaming source is unavailable for the active Profile");
        }
        PlayerLocationSample live;
        if (!ReadCurrentPlayerLocation(live) || live.controller == 0) {
            return Status(BACKLANE_STATUS_V1_FAILED, "local player chain is unreadable");
        }
        std::uintptr_t vtable{};
        std::uintptr_t streaming_source{};
        if (!ReadValue(*memory, live.controller, vtable) || vtable == 0 ||
            !ReadPointerAt(
                *memory, vtable,
                Layout(profile, "controller.streamingSourceVtableOffset"),
                streaming_source) ||
            streaming_source == 0) {
            return Status(BACKLANE_STATUS_V1_UNAVAILABLE,
                          "PlayerController streaming source is unavailable");
        }
        if (streaming_source_override == nullptr) {
            streaming_source_override = std::make_unique<Ue5StreamingSourceOverride>();
        }
        if (!streaming_source_override->Install(live.controller, streaming_source)) {
            return Status(BACKLANE_STATUS_V1_FAILED,
                          "streaming source hook is unavailable");
        }
        streaming_source_override->SetOverride(position, rotation, redirect_rotation, duration);
        return Status(BACKLANE_STATUS_V1_OK);
    }

void ExpireStreamingOverride() noexcept {
        if (streaming_source_override != nullptr) {
            streaming_source_override->Expire(std::chrono::steady_clock::now());
        }
    }

void RemoveStreamingOverride() noexcept {
        if (streaming_source_override != nullptr) streaming_source_override->Remove();
    }

static BacklaneStatusV1 SetStreamingOverride(
        void* user, const BacklaneUe5StreamingSourceOverrideV1* request) noexcept {
        if (request == nullptr || request->struct_size < sizeof(*request) ||
            (request->flags & ~BACKLANE_UE5_STREAMING_SOURCE_OVERRIDE_V1_ROTATION) != 0) {
            return Status(BACKLANE_STATUS_V1_INVALID_ARGUMENT);
        }
        auto& state = *static_cast<State*>(user);
        const DWORD bound_game_thread = state.game_thread_id.load(std::memory_order_acquire);
        if (bound_game_thread == 0 || bound_game_thread != GetCurrentThreadId()) {
            return Status(BACKLANE_STATUS_V1_CONFLICT,
                          "streaming override requires the Game thread");
        }
        const std::array<double, 3> position{
            request->position[0], request->position[1], request->position[2]};
        const std::array<double, 3> rotation{
            request->rotation[0], request->rotation[1], request->rotation[2]};
        const bool redirect_rotation =
            (request->flags & BACKLANE_UE5_STREAMING_SOURCE_OVERRIDE_V1_ROTATION) != 0;
        if (redirect_rotation &&
            !std::ranges::all_of(rotation, [](double value) { return std::isfinite(value); })) {
            return Status(BACKLANE_STATUS_V1_INVALID_ARGUMENT,
                          "streaming override rotation is not finite");
        }
        std::scoped_lock lock(state.mutex);
        // An arrival hold is already keeping this slot on the destination the character was moved
        // to. Letting another consumer overwrite it would stream the wrong area and drop the
        // character through unloaded terrain, so the teleport keeps the slot for its window; the
        // other consumer simply retries after the arrival released it.

        return state.ArmStreamingOverride(
            position, redirect_rotation ? rotation : std::array<double, 3>{},
            redirect_rotation, std::chrono::milliseconds(request->duration_milliseconds));
    }

static BacklaneStatusV1 ClearStreamingOverride(void* user) noexcept {
        auto& state = *static_cast<State*>(user);
        std::scoped_lock lock(state.mutex);
        if (state.streaming_source_override == nullptr) {
            return Status(BACKLANE_STATUS_V1_OK);
        }
        state.streaming_source_override->ClearOverride();
        return Status(BACKLANE_STATUS_V1_OK);
    }
};;

struct Ue5Adapter::State::SemanticServiceEndpoint final {
    class CallLease final {
    public:
        CallLease() = default;
        CallLease(SemanticServiceEndpoint* endpoint, std::shared_ptr<State> state) noexcept
            : endpoint_(endpoint), state_(std::move(state)) {}
        CallLease(const CallLease&) = delete;
        CallLease& operator=(const CallLease&) = delete;
        CallLease(CallLease&& other) noexcept
            : endpoint_(std::exchange(other.endpoint_, nullptr)), state_(std::move(other.state_)) {}
        CallLease& operator=(CallLease&& other) noexcept {
            if (this == &other) return *this;
            Release();
            endpoint_ = std::exchange(other.endpoint_, nullptr);
            state_ = std::move(other.state_);
            return *this;
        }
        ~CallLease() { Release(); }

        [[nodiscard]] explicit operator bool() const noexcept { return state_ != nullptr; }
        [[nodiscard]] void* User() const noexcept { return state_.get(); }

    private:
        void Release() noexcept {
            if (endpoint_ == nullptr) return;
            endpoint_->ReleaseCall();
            endpoint_ = nullptr;
            state_.reset();
        }

        SemanticServiceEndpoint* endpoint_{};
        std::shared_ptr<State> state_;
    };

    explicit SemanticServiceEndpoint(std::weak_ptr<State> state) : state_(std::move(state)) {
        build_service = {
            sizeof(BacklaneUe5BuildServiceV1), BACKLANE_UE5_BUILD_SERVICE_V1_VERSION,
            this, Ue5BuildIdThunk, Ue5ProfileHashThunk, Ue5FeatureStateThunk};
        framework_service = {
            sizeof(BacklaneUe5FrameworkServiceV1), BACKLANE_UE5_FRAMEWORK_SERVICE_V1_VERSION,
            this, GameThreadIdThunk, TickSequenceThunk, IsGameThreadThunk};
        names_service = {
            sizeof(BacklaneUe5NamesServiceV1), BACKLANE_UE5_NAMES_SERVICE_V1_VERSION,
            this, ResolveNameThunk, ResolveFTextThunk, FindNameThunk};
        objects_service = {
            sizeof(BacklaneUe5ObjectsServiceV1), BACKLANE_UE5_OBJECTS_SERVICE_V1_VERSION,
            this, ObjectGenerationThunk, ObjectCountThunk, ObjectSnapshotThunk,
            ObjectSnapshotByHandleThunk, FindExactObjectThunk};
        assets_service = {
            sizeof(BacklaneUe5AssetsServiceV1), BACKLANE_UE5_ASSETS_SERVICE_V1_VERSION,
            this, PrepareAssetClassThunk, EnumerateAssetClassesThunk,
            PrepareAssetStringTableThunk, EnumerateAssetStringTableThunk};
        world_service = {
            sizeof(BacklaneUe5WorldServiceV1), BACKLANE_UE5_WORLD_SERVICE_V1_VERSION,
            this, CurrentWorldThunk, WorldSnapshotThunk};

        streaming_source_service = {
            sizeof(BacklaneUe5StreamingSourceServiceV1),
            BACKLANE_UE5_STREAMING_SOURCE_SERVICE_V1_VERSION,
            this, SetStreamingOverrideThunk, ClearStreamingOverrideThunk};

    }

    [[nodiscard]] CallLease Acquire() noexcept {
        if (!gate_.TryEnter()) return {};
        auto state = state_.lock();
        if (!state) {
            gate_.Leave();
            return {};
        }
        return CallLease(this, std::move(state));
    }

    void Close() noexcept {
        gate_.Close();
    }

    [[nodiscard]] bool IsDrained() const noexcept {
        return gate_.IsDrained();
    }

    [[nodiscard]] bool DrainUntil(
        std::chrono::steady_clock::time_point deadline) noexcept {
        return gate_.DrainUntil(deadline);
    }

    BacklaneUe5StreamingSourceServiceV1 streaming_source_service{};

private:
    void ReleaseCall() noexcept {
        gate_.Leave();
    }

    static BacklaneStatusV1 StoppedStatus() noexcept {
        return Status(BACKLANE_STATUS_V1_UNAVAILABLE, "UE5 services are stopped");
    }

    static BacklaneStatusV1 BACKLANE_CALL Ue5BuildIdThunk(
        void* user, char* destination, std::size_t* size) noexcept {
        auto lease = static_cast<SemanticServiceEndpoint*>(user)->Acquire();
        return lease ? State::BuildId(lease.User(), destination, size) : StoppedStatus();
    }

    static BacklaneStatusV1 BACKLANE_CALL Ue5ProfileHashThunk(
        void* user, char* destination, std::size_t* size) noexcept {
        auto lease = static_cast<SemanticServiceEndpoint*>(user)->Acquire();
        return lease ? State::ProfileHash(lease.User(), destination, size) : StoppedStatus();
    }

    static std::uint32_t BACKLANE_CALL Ue5FeatureStateThunk(
        void* user, BacklaneStringViewV1 id) noexcept {
        auto lease = static_cast<SemanticServiceEndpoint*>(user)->Acquire();
        return lease ? State::FeatureStateThunk(lease.User(), id) : BACKLANE_FEATURE_V1_UNAVAILABLE;
    }

    static std::uint32_t BACKLANE_CALL GameThreadIdThunk(void* user) noexcept {
        auto lease = static_cast<SemanticServiceEndpoint*>(user)->Acquire();
        return lease ? State::GameThreadIdThunk(lease.User()) : 0;
    }

    static std::uint64_t BACKLANE_CALL TickSequenceThunk(void* user) noexcept {
        auto lease = static_cast<SemanticServiceEndpoint*>(user)->Acquire();
        return lease ? State::TickSequenceThunk(lease.User()) : 0;
    }

    static int BACKLANE_CALL IsGameThreadThunk(void* user) noexcept {
        auto lease = static_cast<SemanticServiceEndpoint*>(user)->Acquire();
        return lease ? State::IsGameThreadThunk(lease.User()) : 0;
    }

    static BacklaneStatusV1 BACKLANE_CALL ResolveNameThunk(
        void* user, std::uint32_t name_id, char* destination, std::size_t* size) noexcept {
        auto lease = static_cast<SemanticServiceEndpoint*>(user)->Acquire();
        return lease ? State::ResolveName(lease.User(), name_id, destination, size) : StoppedStatus();
    }

    static BacklaneStatusV1 BACKLANE_CALL FindNameThunk(
        void* user, const BacklaneStringViewV1 name, std::uint32_t* name_id) noexcept {
        auto lease = static_cast<SemanticServiceEndpoint*>(user)->Acquire();
        return lease ? State::FindName(lease.User(), name, name_id) : StoppedStatus();
    }

    static BacklaneStatusV1 BACKLANE_CALL ResolveFTextThunk(
        void* user, std::uintptr_t address, char* destination, std::size_t* size) noexcept {
        auto lease = static_cast<SemanticServiceEndpoint*>(user)->Acquire();
        return lease ? State::ResolveFText(lease.User(), address, destination, size) : StoppedStatus();
    }

    static std::uint64_t BACKLANE_CALL ObjectGenerationThunk(void* user) noexcept {
        auto lease = static_cast<SemanticServiceEndpoint*>(user)->Acquire();
        return lease ? State::ObjectGeneration(lease.User()) : 0;
    }

    static std::uint32_t BACKLANE_CALL ObjectCountThunk(void* user) noexcept {
        auto lease = static_cast<SemanticServiceEndpoint*>(user)->Acquire();
        return lease ? State::ObjectCount(lease.User()) : 0;
    }

    static BacklaneStatusV1 BACKLANE_CALL ObjectSnapshotThunk(
        void* user, std::uint32_t index, BacklaneUe5ObjectSnapshotV1* snapshot) noexcept {
        auto lease = static_cast<SemanticServiceEndpoint*>(user)->Acquire();
        return lease ? State::ObjectSnapshot(lease.User(), index, snapshot) : StoppedStatus();
    }

    static BacklaneStatusV1 BACKLANE_CALL ObjectSnapshotByHandleThunk(
        void* user, BacklaneGenerationHandleV1 handle, BacklaneUe5ObjectSnapshotV1* snapshot) noexcept {
        auto lease = static_cast<SemanticServiceEndpoint*>(user)->Acquire();
        return lease ? State::ObjectSnapshotByHandle(lease.User(), handle, snapshot) : StoppedStatus();
    }

    static BacklaneStatusV1 BACKLANE_CALL FindExactObjectThunk(
        void* user,
        BacklaneStringViewV1 path,
        BacklaneGenerationHandleV1* handle) noexcept {
        auto lease = static_cast<SemanticServiceEndpoint*>(user)->Acquire();
        return lease
            ? State::FindExactObject(lease.User(), path, handle)
            : StoppedStatus();
    }

    static BacklaneStatusV1 BACKLANE_CALL CurrentWorldThunk(
        void* user, BacklaneGenerationHandleV1* handle) noexcept {
        auto lease = static_cast<SemanticServiceEndpoint*>(user)->Acquire();
        return lease ? State::CurrentWorld(lease.User(), handle) : StoppedStatus();
    }

    static BacklaneStatusV1 BACKLANE_CALL WorldSnapshotThunk(
        void* user, BacklaneGenerationHandleV1 handle, BacklaneUe5WorldSnapshotV1* snapshot) noexcept {
        auto lease = static_cast<SemanticServiceEndpoint*>(user)->Acquire();
        return lease ? State::WorldSnapshot(lease.User(), handle, snapshot) : StoppedStatus();
    }

    // A caller inside the Game callback domain gets the outcome -- including the step that
    // refused it -- straight back. A caller on the render/UI thread cannot touch the movement
    // component, so its request is queued for the Game tick and the outcome shows up in the next
    // snapshot instead.

    static BacklaneStatusV1 BACKLANE_CALL SetStreamingOverrideThunk(
        void* user,
        const BacklaneUe5StreamingSourceOverrideV1* request) noexcept {
        auto lease = static_cast<SemanticServiceEndpoint*>(user)->Acquire();
        return lease ? State::SetStreamingOverride(lease.User(), request) : StoppedStatus();
    }

    static BacklaneStatusV1 BACKLANE_CALL ClearStreamingOverrideThunk(void* user) noexcept {
        auto lease = static_cast<SemanticServiceEndpoint*>(user)->Acquire();
        return lease ? State::ClearStreamingOverride(lease.User()) : StoppedStatus();
    }

    static BacklaneStatusV1 BACKLANE_CALL PrepareAssetClassThunk(void* user, BacklaneStringViewV1 path) noexcept {
        auto lease = static_cast<SemanticServiceEndpoint*>(user)->Acquire();
        return lease ? static_cast<State*>(lease.User())->PrepareAssetClass(path) : StoppedStatus();
    }
    static BacklaneStatusV1 BACKLANE_CALL EnumerateAssetClassesThunk(void* user, BacklaneStringViewV1 path,
        BacklaneUe5AssetClassVisitorV1 visitor, void* visitor_user) noexcept {
        auto lease = static_cast<SemanticServiceEndpoint*>(user)->Acquire();
        return lease ? static_cast<State*>(lease.User())->EnumerateAssetClasses(path, visitor, visitor_user) : StoppedStatus();
    }
    static BacklaneStatusV1 BACKLANE_CALL PrepareAssetStringTableThunk(void* user, BacklaneStringViewV1 path) noexcept {
        auto lease = static_cast<SemanticServiceEndpoint*>(user)->Acquire();
        return lease ? static_cast<State*>(lease.User())->PrepareAssetStringTable(path) : StoppedStatus();
    }
    static BacklaneStatusV1 BACKLANE_CALL EnumerateAssetStringTableThunk(void* user, BacklaneStringViewV1 path,
        BacklaneUe5StringTableVisitorV1 visitor, void* visitor_user) noexcept {
        auto lease = static_cast<SemanticServiceEndpoint*>(user)->Acquire();
        return lease ? static_cast<State*>(lease.User())->EnumerateAssetStringTable(path, visitor, visitor_user) : StoppedStatus();
    }

    // The engine is owned by State; the lease keeps State alive for the call.

    std::weak_ptr<State> state_;
    AdmissionGate gate_;

public:
    BacklaneUe5BuildServiceV1 build_service{};
    BacklaneUe5FrameworkServiceV1 framework_service{};
    BacklaneUe5NamesServiceV1 names_service{};
    BacklaneUe5ObjectsServiceV1 objects_service{};
    BacklaneUe5WorldServiceV1 world_service{};
    BacklaneUe5AssetsServiceV1 assets_service{};
};

struct Ue5Adapter::State::CallbackEndpoint final {
    class CallLease final {
    public:
        CallLease() = default;
        CallLease(
            CallbackEndpoint* endpoint,
            std::shared_ptr<const TickCallback> callback) noexcept
            : endpoint_(endpoint), callback_(std::move(callback)) {}
        CallLease(const CallLease&) = delete;
        CallLease& operator=(const CallLease&) = delete;
        CallLease(CallLease&& other) noexcept
            : endpoint_(std::exchange(other.endpoint_, nullptr)),
              callback_(std::move(other.callback_)) {}
        CallLease& operator=(CallLease&& other) noexcept {
            if (this == &other) return *this;
            Release();
            endpoint_ = std::exchange(other.endpoint_, nullptr);
            callback_ = std::move(other.callback_);
            return *this;
        }
        ~CallLease() { Release(); }

        [[nodiscard]] explicit operator bool() const noexcept {
            return callback_ != nullptr;
        }

        void Invoke(double delta_seconds) const {
            (*callback_)(delta_seconds);
        }

    private:
        void Release() noexcept {
            if (endpoint_ == nullptr) return;
            callback_.reset();
            endpoint_->ReleaseCall();
            endpoint_ = nullptr;
        }

        CallbackEndpoint* endpoint_{};
        std::shared_ptr<const TickCallback> callback_;
    };

    explicit CallbackEndpoint(std::shared_ptr<const TickCallback> callback) noexcept
        : callback_(std::move(callback)) {}

    [[nodiscard]] CallLease Acquire() noexcept {
        if (!gate_.TryEnter()) return {};
        auto callback = callback_.load(std::memory_order_acquire);
        if (!callback) {
            gate_.Leave();
            return {};
        }
        return CallLease(this, std::move(callback));
    }

    void Close() noexcept {
        gate_.Close();
    }

    [[nodiscard]] std::shared_ptr<const TickCallback> Clear() noexcept {
        return callback_.exchange({}, std::memory_order_acq_rel);
    }

    [[nodiscard]] std::shared_ptr<const TickCallback> Set(
        std::shared_ptr<const TickCallback> callback) noexcept {
        return callback_.exchange(std::move(callback), std::memory_order_acq_rel);
    }

    [[nodiscard]] bool IsDrained() const noexcept {
        return gate_.IsDrained();
    }

    [[nodiscard]] bool DrainUntil(
        std::chrono::steady_clock::time_point deadline) noexcept {
        return gate_.DrainUntil(deadline);
    }

private:
    void ReleaseCall() noexcept {
        gate_.Leave();
    }

    AdmissionGate gate_;
    std::atomic<std::shared_ptr<const TickCallback>> callback_;
};

struct Ue5Adapter::State::AhudServiceEndpoint final {
    struct Subscription final {
        class CallLease final {
        public:
            CallLease() = default;
            explicit CallLease(std::shared_ptr<Subscription> subscription) noexcept
                : subscription_(std::move(subscription)) {}
            CallLease(const CallLease&) = delete;
            CallLease& operator=(const CallLease&) = delete;
            CallLease(CallLease&&) noexcept = default;
            CallLease& operator=(CallLease&&) noexcept = delete;
            ~CallLease() {
                if (subscription_) subscription_->gate.Leave();
            }

            [[nodiscard]] explicit operator bool() const noexcept {
                return subscription_ != nullptr;
            }

            void Invoke(const BacklaneUe5AhudFrameV1* frame) const {
                subscription_->callback(subscription_->callback_user, frame);
            }

        private:
            std::shared_ptr<Subscription> subscription_;
        };

        Subscription(
            const std::uint64_t id_value,
            const std::uint64_t generation_value,
            const BacklaneUe5AhudDrawCallbackV1 callback_value,
            void* const callback_user_value) noexcept
            : id(id_value),
              generation(generation_value),
              callback(callback_value),
              callback_user(callback_user_value) {}

        [[nodiscard]] CallLease Acquire(
            const std::shared_ptr<Subscription>& self) noexcept {
            return gate.TryEnter() ? CallLease(self) : CallLease{};
        }

        void Close() noexcept {
            gate.Close();
        }

        [[nodiscard]] bool DrainUntil(
            const std::chrono::steady_clock::time_point deadline) noexcept {
            return gate.DrainUntil(deadline);
        }

        [[nodiscard]] bool IsDrained() const noexcept {
            return gate.IsDrained();
        }

        const std::uint64_t id{};
        const std::uint64_t generation{};
        const BacklaneUe5AhudDrawCallbackV1 callback{};
        void* const callback_user{};
        AdmissionGate gate;
    };

    class ServiceCallLease final {
    public:
        ServiceCallLease() = default;
        ServiceCallLease(AhudServiceEndpoint* endpoint, std::shared_ptr<State> state) noexcept
            : endpoint_(endpoint), state_(std::move(state)) {}
        ServiceCallLease(const ServiceCallLease&) = delete;
        ServiceCallLease& operator=(const ServiceCallLease&) = delete;
        ServiceCallLease(ServiceCallLease&& other) noexcept
            : endpoint_(std::exchange(other.endpoint_, nullptr)),
              state_(std::move(other.state_)) {}
        ServiceCallLease& operator=(ServiceCallLease&& other) noexcept {
            if (this == &other) return *this;
            Release();
            endpoint_ = std::exchange(other.endpoint_, nullptr);
            state_ = std::move(other.state_);
            return *this;
        }
        ~ServiceCallLease() { Release(); }

        [[nodiscard]] explicit operator bool() const noexcept {
            return state_ != nullptr;
        }

        [[nodiscard]] const std::shared_ptr<State>& StateOwner() const noexcept {
            return state_;
        }

    private:
        void Release() noexcept {
            if (endpoint_ == nullptr) return;
            state_.reset();
            endpoint_->gate_.Leave();
            endpoint_ = nullptr;
        }

        AhudServiceEndpoint* endpoint_{};
        std::shared_ptr<State> state_;
    };

    AhudServiceEndpoint(std::weak_ptr<State> state, const std::uint64_t generation) noexcept
        : state_(std::move(state)), generation_(generation == 0 ? 1 : generation) {
        service = {
            sizeof(BacklaneUe5AhudServiceV1), BACKLANE_UE5_AHUD_SERVICE_V1_VERSION,
            this, SubscribeThunk, UnsubscribeThunk};
    }

    [[nodiscard]] ServiceCallLease Acquire() noexcept {
        if (!gate_.TryEnter()) return {};
        auto state = state_.lock();
        if (!state) {
            gate_.Leave();
            return {};
        }
        return ServiceCallLease(this, std::move(state));
    }

    void Close() noexcept {
        gate_.Close();
        callback_gate_.Close();
        const auto state = state_.lock();
        {
            std::scoped_lock lock(mutex_);
            closed_ = true;
            for (const auto& [id, subscription] : subscriptions_) {
                static_cast<void>(id);
                subscription->Close();
            }
            if (state) {
                state->ahud_demand.store(false, std::memory_order_release);
            }
        }
    }

    [[nodiscard]] bool IsDrained() const noexcept {
        if (!gate_.IsDrained() || !callback_gate_.IsDrained()) return false;
        std::scoped_lock lock(mutex_);
        return std::ranges::all_of(subscriptions_, [](const auto& entry) {
            return entry.second->IsDrained();
        });
    }

    [[nodiscard]] bool DrainUntil(
        const std::chrono::steady_clock::time_point deadline) noexcept {
        if (!gate_.DrainUntil(deadline) || !callback_gate_.DrainUntil(deadline)) {
            return false;
        }
        std::vector<std::shared_ptr<Subscription>> subscriptions;
        try {
            std::scoped_lock lock(mutex_);
            subscriptions.reserve(subscriptions_.size());
            for (const auto& [id, subscription] : subscriptions_) {
                static_cast<void>(id);
                subscriptions.push_back(subscription);
            }
        } catch (...) {
            return false;
        }
        return std::ranges::all_of(subscriptions, [deadline](const auto& subscription) {
            return subscription->DrainUntil(deadline);
        });
    }

    void Dispatch(const void* state, const BacklaneUe5AhudFrameV1* frame) noexcept {
        std::vector<std::shared_ptr<Subscription>> subscriptions;
        try {
            {
                std::scoped_lock lock(mutex_);
                if (closed_) return;
                subscriptions.reserve(subscriptions_.size());
                for (const auto& [id, subscription] : subscriptions_) {
                    static_cast<void>(id);
                    subscriptions.push_back(subscription);
                }
            }
            for (const auto& subscription : subscriptions) {
                if (!callback_gate_.TryEnter()) return;
                const auto leave_callback_gate = std::unique_ptr<AdmissionGate, void(*)(AdmissionGate*)>(
                    &callback_gate_, [](AdmissionGate* gate) { gate->Leave(); });
                auto lease = subscription->Acquire(subscription);
                if (!lease) continue;
                const ActiveAhudCallbackScope callback_scope(state, subscription.get());
                try {
                    lease.Invoke(frame);
                } catch (...) {
                }
            }
        } catch (...) {
        }
    }

    BacklaneUe5AhudServiceV1 service{};

private:
    [[nodiscard]] BacklaneStatusV1 Subscribe(
        const std::shared_ptr<State>& state,
        const BacklaneUe5AhudDrawCallbackV1 callback,
        void* const callback_user,
        BacklaneGenerationHandleV1* const handle) noexcept {
        if (handle == nullptr || callback == nullptr) {
            return Status(
                BACKLANE_STATUS_V1_INVALID_ARGUMENT,
                "AHUD subscription callback and handle are required");
        }
        *handle = {};
        {
            std::scoped_lock state_lock(state->mutex);
            if (!state->started.load(std::memory_order_acquire) ||
                !state->AhudFeatureAvailable()) {
                return StoppedStatus();
            }
        }

        try {
            std::shared_ptr<Subscription> subscription;
            {
                std::scoped_lock lock(mutex_);
                if (closed_) return StoppedStatus();
                if (next_id_ == (std::numeric_limits<std::uint64_t>::max)()) {
                    return Status(
                        BACKLANE_STATUS_V1_UNAVAILABLE,
                        "AHUD subscription handle space is exhausted");
                }
                const std::uint64_t id = ++next_id_;
                subscription = std::make_shared<Subscription>(
                    id, generation_, callback, callback_user);
                subscriptions_.emplace(id, subscription);
                *handle = {id, generation_};
                state->ahud_demand.store(true, std::memory_order_release);
            }
            return Status(BACKLANE_STATUS_V1_OK);
        } catch (...) {
            return Status(BACKLANE_STATUS_V1_FAILED, "AHUD subscription allocation failed");
        }
    }

    [[nodiscard]] BacklaneStatusV1 Unsubscribe(
        const std::shared_ptr<State>& state,
        const BacklaneGenerationHandleV1 handle) noexcept {
        std::shared_ptr<Subscription> subscription;
        bool has_subscribers{};
        {
            std::scoped_lock lock(mutex_);
            const auto found = subscriptions_.find(handle.id);
            if (handle.id == 0 || handle.generation != generation_ ||
                found == subscriptions_.end()) {
                return Status(
                    BACKLANE_STATUS_V1_NOT_FOUND,
                    "AHUD subscription handle is not found");
            }
            subscription = std::move(found->second);
            subscriptions_.erase(found);
            has_subscribers = !closed_ && !subscriptions_.empty();
            state->ahud_demand.store(has_subscribers, std::memory_order_release);
        }
        subscription->Close();
        if (g_active_ahud_subscription_state.Get() == subscription.get()) {
            return Status(BACKLANE_STATUS_V1_OK);
        }
        return subscription->DrainUntil(
                   std::chrono::steady_clock::time_point::max())
            ? Status(BACKLANE_STATUS_V1_OK)
            : Status(BACKLANE_STATUS_V1_TIMEOUT, "AHUD subscription drain timed out");
    }

    static BacklaneStatusV1 StoppedStatus() noexcept {
        return Status(BACKLANE_STATUS_V1_UNAVAILABLE, "AHUD service is stopped");
    }

    static BacklaneStatusV1 BACKLANE_CALL SubscribeThunk(
        void* const user,
        const BacklaneUe5AhudDrawCallbackV1 callback,
        void* const callback_user,
        BacklaneGenerationHandleV1* const handle) noexcept {
        auto* const endpoint = static_cast<AhudServiceEndpoint*>(user);
        auto lease = endpoint->Acquire();
        return lease
            ? endpoint->Subscribe(lease.StateOwner(), callback, callback_user, handle)
            : StoppedStatus();
    }

    static BacklaneStatusV1 BACKLANE_CALL UnsubscribeThunk(
        void* const user,
        const BacklaneGenerationHandleV1 handle) noexcept {
        auto* const endpoint = static_cast<AhudServiceEndpoint*>(user);
        auto lease = endpoint->Acquire();
        return lease
            ? endpoint->Unsubscribe(lease.StateOwner(), handle)
            : StoppedStatus();
    }

    std::weak_ptr<State> state_;
    const std::uint64_t generation_{};
    AdmissionGate gate_;
    AdmissionGate callback_gate_;
    mutable std::mutex mutex_;
    std::unordered_map<std::uint64_t, std::shared_ptr<Subscription>> subscriptions_;
    std::uint64_t next_id_{};
    bool closed_{};
};

struct Ue5Adapter::State::ProcessEventServiceEndpoint final {
    struct Subscription final {
        Subscription(
            const std::uint64_t id_value, const std::uint64_t generation_value,
            const BacklaneUe5ProcessEventCallbackV1 callback_value,
            void* const callback_user_value) noexcept
            : id(id_value), generation(generation_value), callback(callback_value),
              callback_user(callback_user_value) {}
        const std::uint64_t id{};
        const std::uint64_t generation{};
        const BacklaneUe5ProcessEventCallbackV1 callback{};
        void* const callback_user{};
        AdmissionGate gate;
    };

    using SubscriptionList = std::vector<std::shared_ptr<Subscription>>;

    class ServiceLease final {
    public:
        ServiceLease() = default;
        ServiceLease(ProcessEventServiceEndpoint* endpoint,
                     std::shared_ptr<State> state) noexcept
            : endpoint_(endpoint), state_(std::move(state)) {}
        ServiceLease(const ServiceLease&) = delete;
        ServiceLease(ServiceLease&& other) noexcept
            : endpoint_(std::exchange(other.endpoint_, nullptr)),
              state_(std::move(other.state_)) {}
        ~ServiceLease() { Release(); }
        [[nodiscard]] explicit operator bool() const noexcept { return state_ != nullptr; }
        [[nodiscard]] const std::shared_ptr<State>& StateOwner() const noexcept {
            return state_;
        }
    private:
        void Release() noexcept {
            if (endpoint_ == nullptr) return;
            state_.reset();
            endpoint_->gate_.Leave();
            endpoint_ = nullptr;
        }
        ProcessEventServiceEndpoint* endpoint_{};
        std::shared_ptr<State> state_;
    };

    ProcessEventServiceEndpoint(std::weak_ptr<State> state, const std::uint64_t generation) noexcept
        : state_(std::move(state)), generation_(generation == 0 ? 1 : generation) {
        service = {sizeof(BacklaneUe5ProcessEventServiceV1),
                   BACKLANE_UE5_PROCESS_EVENT_SERVICE_V1_VERSION, this,
                   SubscribeThunk, UnsubscribeThunk, InvokeThunk};
        subscriptions_snapshot_.store(
            std::make_shared<const SubscriptionList>(), std::memory_order_release);
    }

    ServiceLease Acquire() noexcept {
        if (!gate_.TryEnter()) return {};
        auto state = state_.lock();
        if (!state) {
            gate_.Leave();
            return {};
        }
        return ServiceLease(this, std::move(state));
    }

    void Close() noexcept {
        gate_.Close();
        callback_gate_.Close();
        std::scoped_lock lock(mutex_);
        closed_.store(true, std::memory_order_release);
        for (const auto& [id, subscription] : subscriptions_) {
            static_cast<void>(id);
            subscription->gate.Close();
        }
    }

    bool DrainUntil(const std::chrono::steady_clock::time_point deadline) noexcept {
        if (!gate_.DrainUntil(deadline) || !callback_gate_.DrainUntil(deadline)) return false;
        const auto subscriptions = subscriptions_snapshot_.load(std::memory_order_acquire);
        return subscriptions != nullptr && std::ranges::all_of(*subscriptions, [deadline](const auto& subscription) {
            return subscription->gate.DrainUntil(deadline);
        });
    }

    void Dispatch(const std::uintptr_t object, const std::uintptr_t function,
                  void* const parameters) noexcept {
        if (object == 0 || function == 0) return;
        try {
            const auto subscriptions = subscriptions_snapshot_.load(std::memory_order_acquire);
            if (closed_.load(std::memory_order_acquire) || subscriptions == nullptr) return;
            for (const auto& subscription : *subscriptions) {
                if (!callback_gate_.TryEnter()) return;
                const auto leave = std::unique_ptr<AdmissionGate, void(*)(AdmissionGate*)>(
                    &callback_gate_, [](AdmissionGate* gate) { gate->Leave(); });
                if (!subscription->gate.TryEnter()) continue;
                try {
                    subscription->callback(subscription->callback_user, object, function,
                                           parameters);
                } catch (...) {
                }
                subscription->gate.Leave();
            }
        } catch (...) {
        }
    }

    BacklaneUe5ProcessEventServiceV1 service{};

private:
    static BacklaneStatusV1 StoppedStatus() noexcept {
        return Status(BACKLANE_STATUS_V1_UNAVAILABLE, "ProcessEvent service is stopped");
    }

    BacklaneStatusV1 Subscribe(const std::shared_ptr<State>& state,
                              const BacklaneUe5ProcessEventCallbackV1 callback,
                              void* const callback_user,
                              BacklaneGenerationHandleV1* const handle) noexcept {
        if (handle == nullptr || callback == nullptr) {
            return Status(BACKLANE_STATUS_V1_INVALID_ARGUMENT,
                          "ProcessEvent subscription callback and handle are required");
        }
        *handle = {};
        if (!state->started.load(std::memory_order_acquire) ||
            !state->framework_hook_ready || !state->process_event_hook_ready) {
            return StoppedStatus();
        }
        try {
            std::scoped_lock lock(mutex_);
            if (closed_.load(std::memory_order_acquire) ||
                next_id_ == (std::numeric_limits<std::uint64_t>::max)()) {
                return StoppedStatus();
            }
            const auto id = ++next_id_;
            auto subscription = std::make_shared<Subscription>(
                id, generation_, callback, callback_user);
            subscriptions_.emplace(id, subscription);
            auto next = std::make_shared<SubscriptionList>();
            const auto current = subscriptions_snapshot_.load(std::memory_order_acquire);
            if (current != nullptr) *next = *current;
            next->push_back(std::move(subscription));
            subscriptions_snapshot_.store(std::move(next), std::memory_order_release);
            *handle = {id, generation_};
            return Status(BACKLANE_STATUS_V1_OK);
        } catch (...) {
            return Status(BACKLANE_STATUS_V1_FAILED, "ProcessEvent subscription allocation failed");
        }
    }

    BacklaneStatusV1 Unsubscribe(const BacklaneGenerationHandleV1 handle) noexcept {
        std::shared_ptr<Subscription> subscription;
        {
            std::scoped_lock lock(mutex_);
            const auto found = subscriptions_.find(handle.id);
            if (handle.id == 0 || handle.generation != generation_ ||
                found == subscriptions_.end()) {
                return Status(BACKLANE_STATUS_V1_NOT_FOUND,
                              "ProcessEvent subscription handle is not found");
            }
            subscription = std::move(found->second);
            subscriptions_.erase(found);
            auto next = std::make_shared<SubscriptionList>();
            next->reserve(subscriptions_.size());
            for (const auto& [id, candidate] : subscriptions_) {
                static_cast<void>(id);
                next->push_back(candidate);
            }
            subscriptions_snapshot_.store(std::move(next), std::memory_order_release);
        }
        subscription->gate.Close();
        return subscription->gate.DrainUntil(std::chrono::steady_clock::time_point::max())
            ? Status(BACKLANE_STATUS_V1_OK)
            : Status(BACKLANE_STATUS_V1_TIMEOUT, "ProcessEvent subscription drain timed out");
    }

    static BacklaneStatusV1 BACKLANE_CALL InvokeThunk(
        void* user, const BacklaneGenerationHandleV1 object_handle,
        const BacklaneGenerationHandleV1 function_handle,
        void* const parameters, const std::size_t parameter_size) noexcept {
        auto* endpoint = static_cast<ProcessEventServiceEndpoint*>(user);
        auto lease = endpoint->Acquire();
        if (!lease) return StoppedStatus();
        try {
            auto& state = *lease.StateOwner();
            const auto game_thread = state.game_thread_id.load(std::memory_order_acquire);
            if (game_thread == 0 || game_thread != GetCurrentThreadId()) {
                return Status(BACKLANE_STATUS_V1_CONFLICT,
                              "ProcessEvent invoke requires the Game thread");
            }
            ProcessEventInvoker invoker;
            std::uintptr_t object{}, function{};
            std::uint16_t parms_size{};
            {
                std::scoped_lock lock(state.mutex);
                const auto parms_offset = Layout(state.profile, "ufunction.parmsSize");
                if (!state.started.load(std::memory_order_acquire) ||
                    !state.process_event_invoker || state.object_registry.items == 0 ||
                    !state.resolution.FeatureAvailable("ue5.objects") || parms_offset < 0) {
                    return Status(BACKLANE_STATUS_V1_UNAVAILABLE,
                                  "ProcessEvent invocation prerequisites are unavailable");
                }
                if (!state.ResolveObjectHandleLocked(object_handle, object) ||
                    !state.ResolveObjectHandleLocked(function_handle, function)) {
                    return Status(BACKLANE_STATUS_V1_NOT_FOUND,
                                  "ProcessEvent object or function handle is stale");
                }
                std::uintptr_t parms_address{};
                if (!AddAddress(function, parms_offset, parms_address) ||
                    !ReadValue(*state.memory, parms_address, parms_size)) {
                    return Status(BACKLANE_STATUS_V1_NOT_FOUND,
                                  "ProcessEvent function parameter size is unreadable");
                }
                if (parms_size != 0 && parameters == nullptr) {
                    return Status(BACKLANE_STATUS_V1_INVALID_ARGUMENT,
                                  "ProcessEvent parameter buffer is required");
                }
                if (parameter_size < parms_size) {
                    return Status(BACKLANE_STATUS_V1_BUFFER_TOO_SMALL,
                                  "ProcessEvent parameter buffer is too small");
                }
                invoker = state.process_event_invoker;
            }
            // Engine calls may synchronously re-enter the shared hook and SDK.
            // Keep the service lease, but never the state lock, across that call.
            return InvokeProcessEventGuarded(invoker, object, function, parameters, parms_size)
                ? Status(BACKLANE_STATUS_V1_OK)
                : Status(BACKLANE_STATUS_V1_FAILED, "ProcessEvent invocation failed");
        } catch (...) {
            return Status(BACKLANE_STATUS_V1_FAILED, "ProcessEvent invocation failed");
        }
    }

    static BacklaneStatusV1 BACKLANE_CALL SubscribeThunk(
        void* user, const BacklaneUe5ProcessEventCallbackV1 callback,
        void* callback_user, BacklaneGenerationHandleV1* handle) noexcept {
        auto* endpoint = static_cast<ProcessEventServiceEndpoint*>(user);
        auto lease = endpoint->Acquire();
        return lease ? endpoint->Subscribe(lease.StateOwner(), callback, callback_user, handle)
                     : StoppedStatus();
    }

    static BacklaneStatusV1 BACKLANE_CALL UnsubscribeThunk(
        void* user, const BacklaneGenerationHandleV1 handle) noexcept {
        auto* endpoint = static_cast<ProcessEventServiceEndpoint*>(user);
        auto lease = endpoint->Acquire();
        return lease ? endpoint->Unsubscribe(handle) : StoppedStatus();
    }

    std::weak_ptr<State> state_;
    const std::uint64_t generation_{};
    AdmissionGate gate_;
    AdmissionGate callback_gate_;
    mutable std::mutex mutex_;
    std::unordered_map<std::uint64_t, std::shared_ptr<Subscription>> subscriptions_;
    std::atomic<std::shared_ptr<const SubscriptionList>> subscriptions_snapshot_;
    std::uint64_t next_id_{};
    std::atomic_bool closed_{};
};

void Ue5Adapter::State::DispatchAhudFrame(
    const std::uintptr_t object,
    const std::uintptr_t function,
    void* const parameters,
    const ProcessEventInvoker& process_event) noexcept {
    if (object == 0 || function == 0 || parameters == nullptr ||
        !process_event ||
        !started.load(std::memory_order_acquire) ||
        GetCurrentThreadId() != game_thread_id.load(std::memory_order_acquire)) {
        return;
    }
    const auto binding = ahud_binding.load(std::memory_order_acquire);
    if (!binding) return;
    const auto& receive = binding->functions[AhudIndex(AhudFunctionKind::ReceiveDrawHud)];
    if (receive.function != function || receive.parms_size == 0) return;

    const auto parameter_bytes = std::span(
        static_cast<const std::uint8_t*>(parameters), receive.parms_size);
    std::int32_t viewport_width{};
    std::int32_t viewport_height{};
    constexpr std::int32_t kMaximumViewportDimension = 1 << 20;
    if (!ReadAhudValue(receive, 0, viewport_width, parameter_bytes) ||
        !ReadAhudValue(receive, 1, viewport_height, parameter_bytes) ||
        viewport_width <= 0 || viewport_height <= 0 ||
        viewport_width > kMaximumViewportDimension ||
        viewport_height > kMaximumViewportDimension) {
        return;
    }

    const auto endpoint = ahud_endpoint.load(std::memory_order_acquire);
    if (!endpoint) return;
    ahud_frame_count.fetch_add(1, std::memory_order_relaxed);
    AhudFrameCallContext context{
        object,
        binding.get(),
        &process_event,
        &ahud_process_event_call_count};
    const BacklaneUe5AhudFrameV1 frame{
        sizeof(BacklaneUe5AhudFrameV1),
        BACKLANE_UE5_AHUD_FRAME_V1_NONE,
        &context,
        static_cast<std::uint32_t>(viewport_width),
        static_cast<std::uint32_t>(viewport_height),
        AhudProject,
        AhudMeasureText,
        AhudDrawText,
        AhudDrawLine,
        AhudDrawRect};
    endpoint->Dispatch(this, &frame);
}

bool Ue5Adapter::State::PublishAvailableServices(const std::weak_ptr<State>& self) {
    const auto endpoint = semantic_endpoint.load(std::memory_order_acquire);
    if (!endpoint) return false;
    const auto semantic_lifetime = std::static_pointer_cast<const void>(endpoint);

    if (!PublishIfMissing(
            BACKLANE_UE5_BUILD_SERVICE_V1_ID,
            BACKLANE_UE5_BUILD_SERVICE_V1_VERSION,
            &endpoint->build_service,
            {}, semantic_lifetime)) {
        return false;
    }
    if (framework_hook_ready && resolution.FeatureAvailable("ue5.framework") &&
        !PublishIfMissing(
            BACKLANE_UE5_FRAMEWORK_SERVICE_V1_ID,
            BACKLANE_UE5_FRAMEWORK_SERVICE_V1_VERSION,
            &endpoint->framework_service,
            {}, semantic_lifetime)) {
        return false;
    }
    const auto current_process_event_endpoint =
        process_event_endpoint.load(std::memory_order_acquire);
    // ProcessEvent is the shared ingress used by plugins and does not depend
    // on the optional AHUD reflection binding.  Publishing it only after the
    // AHUD gate leaves subscribers stuck in waiting-for-service even though
    // the core ProcessEvent hook is already active.
    if (framework_hook_ready && process_event_hook_ready &&
        resolution.FeatureAvailable("ue5.process-event") &&
        current_process_event_endpoint &&
        !PublishIfMissing(
            BACKLANE_UE5_PROCESS_EVENT_SERVICE_V1_ID,
            BACKLANE_UE5_PROCESS_EVENT_SERVICE_V1_VERSION,
            &current_process_event_endpoint->service,
            {}, std::static_pointer_cast<const void>(current_process_event_endpoint))) {
        return false;
    }
    const auto current_ahud_endpoint = ahud_endpoint.load(std::memory_order_acquire);
    if (AhudFeatureAvailable() &&
        (!current_ahud_endpoint ||
         !PublishIfMissing(
             BACKLANE_UE5_AHUD_SERVICE_V1_ID,
             BACKLANE_UE5_AHUD_SERVICE_V1_VERSION,
             &current_ahud_endpoint->service,
             {},
             std::static_pointer_cast<const void>(current_ahud_endpoint)))) {
        return false;
    }
    if (resolution.FeatureAvailable("ue5.names") &&
        !PublishIfMissing(
            BACKLANE_UE5_NAMES_SERVICE_V1_ID,
            BACKLANE_UE5_NAMES_SERVICE_V1_VERSION,
            &endpoint->names_service,
            {}, semantic_lifetime)) {
        return false;
    }
    if (framework_hook_ready && resolution.FeatureAvailable("ue5.objects") &&
        !PublishIfMissing(
            BACKLANE_UE5_OBJECTS_SERVICE_V1_ID,
            BACKLANE_UE5_OBJECTS_SERVICE_V1_VERSION,
            &endpoint->objects_service,
            {}, semantic_lifetime)) {
        return false;
    }
    if (framework_hook_ready && resolution.FeatureAvailable("ue5.world") &&
        !PublishIfMissing(
            BACKLANE_UE5_WORLD_SERVICE_V1_ID,
            BACKLANE_UE5_WORLD_SERVICE_V1_VERSION,
            &endpoint->world_service,
            {}, semantic_lifetime)) {
        return false;
    }
    if (ServiceAvailableForPublication(BACKLANE_UE5_ASSETS_SERVICE_V1_ID) &&
        !PublishIfMissing(
            BACKLANE_UE5_ASSETS_SERVICE_V1_ID,
            BACKLANE_UE5_ASSETS_SERVICE_V1_VERSION,
            &endpoint->assets_service,
            {}, semantic_lifetime)) {
        return false;
    }

    if (framework_hook_ready && Ue5StreamingSourceAvailable() &&
        !PublishIfMissing(
            BACKLANE_UE5_STREAMING_SOURCE_SERVICE_V1_ID,
            BACKLANE_UE5_STREAMING_SOURCE_SERVICE_V1_VERSION,
            &endpoint->streaming_source_service,
            {},
            semantic_lifetime)) {
        return false;
    }

    return true;
}

Ue5Adapter::Ue5Adapter(
    BuildFingerprint fingerprint,
    BuildProfile profile,
    ProfileResolutionSnapshot resolution,
    std::shared_ptr<const SymbolMemory> memory,
    AdapterServiceRegistry& services,
    FeatureLayoutValidatorRegistry feature_layout_validators,
    ProcessEventInvoker process_event_invoker,
    ObjectLookup object_lookup)
    : state_(std::make_shared<State>()) {
    state_->fingerprint = std::move(fingerprint);
    state_->profile = std::move(profile);
    state_->resolution = std::move(resolution);
    state_->memory = std::move(memory);
    state_->feature_layout_validators = std::move(feature_layout_validators);
    state_->services = &services;
    state_->process_event_invoker = std::move(process_event_invoker);
    state_->object_lookup = std::move(object_lookup);
}

Ue5Adapter::~Ue5Adapter() {
    static_cast<void>(Stop(std::chrono::milliseconds::zero()));
}

bool Ue5Adapter::Start(
    bool framework_hook_ready, bool ahud_hook_ready,
    bool process_event_hook_ready) {
    const auto state = state_;
    std::shared_ptr<State::SemanticServiceEndpoint> retired_semantic_endpoint;
    std::shared_ptr<State::CallbackEndpoint> retired_callback_endpoint;
    std::shared_ptr<State::AhudServiceEndpoint> retired_ahud_endpoint;
    std::shared_ptr<State::ProcessEventServiceEndpoint> retired_process_event_endpoint;
    std::unique_lock<std::timed_mutex> lifecycle_lock(state->lifecycle_mutex);
    if (state->stopping.load(std::memory_order_acquire) ||
        state->semantic_endpoint.load(std::memory_order_acquire) ||
        state->callback_endpoint.load(std::memory_order_acquire) ||
        state->ahud_endpoint.load(std::memory_order_acquire) ||
        state->process_event_endpoint.load(std::memory_order_acquire) ||
        (state->draining_semantic_endpoint &&
            !state->draining_semantic_endpoint->IsDrained()) ||
        (state->draining_callback_endpoint &&
            !state->draining_callback_endpoint->IsDrained()) ||
        (state->draining_ahud_endpoint &&
            !state->draining_ahud_endpoint->IsDrained()) ||
        (state->draining_process_event_endpoint &&
            !state->draining_process_event_endpoint->DrainUntil(
                std::chrono::steady_clock::now()))) {
        return false;
    }
    std::unique_lock<std::timed_mutex> lock(state->mutex);
    if (state->started.load(std::memory_order_acquire)) {
        return false;
    }
    retired_semantic_endpoint = std::move(state->draining_semantic_endpoint);
    retired_callback_endpoint = std::move(state->draining_callback_endpoint);
    retired_ahud_endpoint = std::move(state->draining_ahud_endpoint);
    retired_process_event_endpoint = std::move(state->draining_process_event_endpoint);
    const auto lifecycle_generation =
        state->lifecycle_epoch.fetch_add(1, std::memory_order_acq_rel) + 1U;
    state->ResetForStartLocked();
    state->framework_hook_ready = framework_hook_ready;
    state->ahud_hook_ready = ahud_hook_ready;
    state->process_event_hook_ready = process_event_hook_ready;
    if (framework_hook_ready) {

    }
    state->semantic_endpoint.store(
        std::make_shared<State::SemanticServiceEndpoint>(state),
        std::memory_order_release);
    state->callback_endpoint.store(
        std::make_shared<State::CallbackEndpoint>(
            state->configured_tick_callback.load(std::memory_order_acquire)),
        std::memory_order_release);
    state->ahud_endpoint.store(
        std::make_shared<State::AhudServiceEndpoint>(state, lifecycle_generation),
        std::memory_order_release);
    state->process_event_endpoint.store(
        std::make_shared<State::ProcessEventServiceEndpoint>(state, lifecycle_generation),
        std::memory_order_release);
    const auto first_service = state->PublishedCount();
    if (state->PublishAvailableServices(state)) {
        state->started.store(true, std::memory_order_release);
        return true;
    }
    const auto failed_endpoint = state->semantic_endpoint.exchange(
        std::shared_ptr<State::SemanticServiceEndpoint>{}, std::memory_order_acq_rel);
    const auto failed_callback_endpoint = state->callback_endpoint.exchange(
        std::shared_ptr<State::CallbackEndpoint>{}, std::memory_order_acq_rel);
    const auto failed_ahud_endpoint = state->ahud_endpoint.exchange(
        std::shared_ptr<State::AhudServiceEndpoint>{}, std::memory_order_acq_rel);
    if (failed_endpoint) failed_endpoint->Close();
    if (failed_callback_endpoint) failed_callback_endpoint->Close();
    if (failed_ahud_endpoint) failed_ahud_endpoint->Close();
    const auto failed_process_event_endpoint = state->process_event_endpoint.exchange(
        std::shared_ptr<State::ProcessEventServiceEndpoint>{}, std::memory_order_acq_rel);
    if (failed_process_event_endpoint) failed_process_event_endpoint->Close();
    state->RevokePublishedFrom(first_service);

    return false;
}

bool Ue5Adapter::AttachHooks(
    const bool framework_hook_ready,
    const bool process_event_hook_ready,
    const bool actor_process_event_ready) {
    const auto state = state_;
    // Called from a maintenance worker, so neither lock may block it for long: Stop holds the
    // lifecycle lock while it drains callbacks, and the game thread holds the state lock for
    // the whole tick. Failing here just means the retry tries again on its next pass.
    std::unique_lock<std::timed_mutex> lifecycle_lock(state->lifecycle_mutex, std::defer_lock);
    if (!lifecycle_lock.try_lock()) return false;
    if (state->stopping.load(std::memory_order_acquire) ||
        !state->started.load(std::memory_order_acquire)) {
        return false;
    }
    std::unique_lock<std::timed_mutex> lock(state->mutex, std::defer_lock);
    if (!lock.try_lock_for(std::chrono::milliseconds(50))) return false;
    if (framework_hook_ready && !state->framework_hook_ready) {
        state->framework_hook_ready = true;

    }
    if (process_event_hook_ready) state->process_event_hook_ready = true;
    if (actor_process_event_ready) state->ahud_hook_ready = true;
    // PublishIfMissing keeps already published tables untouched, so the services that were
    // available before the hooks came up stay exactly as they were.
    return state->PublishAvailableServices(state);
}

bool Ue5Adapter::Stop(std::chrono::milliseconds timeout) noexcept {
    const auto state = state_;
    const auto bounded_timeout =
        (std::max)(timeout, std::chrono::milliseconds::zero());
    const auto deadline = bounded_timeout == std::chrono::milliseconds::max()
        ? std::chrono::steady_clock::time_point::max()
        : std::chrono::steady_clock::now() + bounded_timeout;
    const bool called_by_active_tick_callback =
        g_active_tick_callback_state.Get() == state.get();
    const bool called_by_active_ahud_callback =
        g_active_ahud_callback_state.Get() == state.get();
    const bool called_by_active_callback =
        called_by_active_tick_callback || called_by_active_ahud_callback;
    std::shared_ptr<State::SemanticServiceEndpoint> semantic_endpoint;
    std::shared_ptr<State::CallbackEndpoint> callback_endpoint;
    std::shared_ptr<State::AhudServiceEndpoint> ahud_endpoint;
    std::shared_ptr<State::ProcessEventServiceEndpoint> process_event_endpoint;
    std::shared_ptr<const TickCallback> detached_endpoint_callback;
    std::shared_ptr<const TickCallback> detached_configured_callback;

    // A callback can safely initiate its own transition, but it must not wait
    // behind another stopper that is already draining that callback.
    if (called_by_active_callback && state->stopping.load(std::memory_order_acquire)) {
        return false;
    }
    std::unique_lock<std::timed_mutex> lifecycle_lock(state->lifecycle_mutex, std::defer_lock);
    const bool lifecycle_locked = called_by_active_callback
        ? lifecycle_lock.try_lock()
        : LockUntil(lifecycle_lock, deadline);
    if (!lifecycle_locked) return false;

    const bool was_started = state->started.exchange(false, std::memory_order_acq_rel);
    if (was_started) state->lifecycle_epoch.fetch_add(1, std::memory_order_acq_rel);
    state->stopping.store(true, std::memory_order_release);
    semantic_endpoint = state->semantic_endpoint.exchange(
        std::shared_ptr<State::SemanticServiceEndpoint>{}, std::memory_order_acq_rel);
    if (semantic_endpoint) {
        semantic_endpoint->Close();
        if (!state->draining_semantic_endpoint) {
            state->draining_semantic_endpoint = semantic_endpoint;
        }
    } else {
        semantic_endpoint = state->draining_semantic_endpoint;
        if (semantic_endpoint) semantic_endpoint->Close();
    }
    callback_endpoint = state->callback_endpoint.exchange(
        std::shared_ptr<State::CallbackEndpoint>{}, std::memory_order_acq_rel);
    if (callback_endpoint) {
        callback_endpoint->Close();
        detached_endpoint_callback = callback_endpoint->Clear();
        if (!state->draining_callback_endpoint) {
            state->draining_callback_endpoint = callback_endpoint;
        }
    } else {
        callback_endpoint = state->draining_callback_endpoint;
        if (callback_endpoint) {
            callback_endpoint->Close();
            detached_endpoint_callback = callback_endpoint->Clear();
        }
    }
    ahud_endpoint = state->ahud_endpoint.exchange(
        std::shared_ptr<State::AhudServiceEndpoint>{}, std::memory_order_acq_rel);
    if (ahud_endpoint) {
        ahud_endpoint->Close();
        if (!state->draining_ahud_endpoint) {
            state->draining_ahud_endpoint = ahud_endpoint;
        }
    } else {
        ahud_endpoint = state->draining_ahud_endpoint;
        if (ahud_endpoint) ahud_endpoint->Close();
    }
    process_event_endpoint = state->process_event_endpoint.exchange(
        std::shared_ptr<State::ProcessEventServiceEndpoint>{}, std::memory_order_acq_rel);
    if (process_event_endpoint) {
        process_event_endpoint->Close();
        if (!state->draining_process_event_endpoint) {
            state->draining_process_event_endpoint = process_event_endpoint;
        }
    } else {
        process_event_endpoint = state->draining_process_event_endpoint;
        if (process_event_endpoint) process_event_endpoint->Close();
    }
    detached_configured_callback = state->configured_tick_callback.exchange(
        {}, std::memory_order_acq_rel);
    lifecycle_lock.unlock();

    // Callback-owned state can execute arbitrary destruction. Release it only
    // after the lifecycle lock no longer protects the stopping generation.
    detached_endpoint_callback.reset();
    detached_configured_callback.reset();

    if (!state->RevokePublishedFromUntil(0, deadline)) return false;

    std::unique_lock<std::timed_mutex> state_lock(state->mutex, std::defer_lock);
    if (!LockUntil(state_lock, deadline)) return false;

    state->ClearSemanticStateForStopLocked();
    state_lock.unlock();

    if (called_by_active_callback) return false;
    if (ahud_endpoint && !ahud_endpoint->DrainUntil(deadline)) return false;
    if (process_event_endpoint && !process_event_endpoint->DrainUntil(deadline)) return false;
    if (callback_endpoint && !callback_endpoint->DrainUntil(deadline)) return false;
    if (semantic_endpoint && !semantic_endpoint->DrainUntil(deadline)) return false;

    std::unique_lock<std::timed_mutex> final_lifecycle_lock(
        state->lifecycle_mutex, std::defer_lock);
    if (!LockUntil(final_lifecycle_lock, deadline)) return false;
    std::shared_ptr<State::SemanticServiceEndpoint> retired_semantic_endpoint;
    std::shared_ptr<State::CallbackEndpoint> retired_callback_endpoint;
    std::shared_ptr<State::AhudServiceEndpoint> retired_ahud_endpoint;
    std::shared_ptr<State::ProcessEventServiceEndpoint> retired_process_event_endpoint;
    if (state->draining_semantic_endpoint == semantic_endpoint) {
        retired_semantic_endpoint = std::move(state->draining_semantic_endpoint);
    }
    if (state->draining_callback_endpoint == callback_endpoint) {
        retired_callback_endpoint = std::move(state->draining_callback_endpoint);
    }
    if (state->draining_ahud_endpoint == ahud_endpoint) {
        retired_ahud_endpoint = std::move(state->draining_ahud_endpoint);
    }
    if (state->draining_process_event_endpoint == process_event_endpoint) {
        retired_process_event_endpoint = std::move(state->draining_process_event_endpoint);
    }
    if (!state->semantic_endpoint.load(std::memory_order_acquire) &&
        !state->callback_endpoint.load(std::memory_order_acquire) &&
        !state->ahud_endpoint.load(std::memory_order_acquire) &&
        !state->process_event_endpoint.load(std::memory_order_acquire)) {
        state->stopping.store(false, std::memory_order_release);
    }
    final_lifecycle_lock.unlock();
    return true;
}

void Ue5Adapter::SetTickCallback(TickCallback callback) {
    const auto state = state_;
    std::shared_ptr<const TickCallback> replacement = MakeTickCallback(std::move(callback));
    std::shared_ptr<const TickCallback> retired_configured;
    std::shared_ptr<const TickCallback> retired_endpoint;
    {
        // Serialize publication with Start/Stop/Clear so a setter that overlaps
        // Stop cannot repopulate the configured callback after Stop detached it.
        std::unique_lock<std::timed_mutex> lifecycle_lock(state->lifecycle_mutex);
        if (state->stopping.load(std::memory_order_acquire)) return;
        retired_configured = state->configured_tick_callback.exchange(
            replacement, std::memory_order_acq_rel);
        const auto endpoint = state->callback_endpoint.load(std::memory_order_acquire);
        if (endpoint) {
            retired_endpoint = endpoint->Set(std::move(replacement));
        }
    }
}

bool Ue5Adapter::ClearTickCallback(std::chrono::milliseconds timeout) noexcept {
    const auto state = state_;
    const bool called_by_active_tick_callback =
        g_active_tick_callback_state.Get() == state.get();
    const auto bounded_timeout =
        (std::max)(timeout, std::chrono::milliseconds::zero());
    const auto deadline = bounded_timeout == std::chrono::milliseconds::max()
        ? std::chrono::steady_clock::time_point::max()
        : std::chrono::steady_clock::now() + bounded_timeout;
    std::unique_lock<std::timed_mutex> lifecycle_lock(state->lifecycle_mutex, std::defer_lock);
    const bool lifecycle_locked = called_by_active_tick_callback
        ? lifecycle_lock.try_lock()
        : LockUntil(lifecycle_lock, deadline);
    if (!lifecycle_locked) return false;
    const auto endpoint = state->callback_endpoint.load(std::memory_order_acquire);
    auto retired_endpoint_callback = endpoint ? endpoint->Clear() : nullptr;
    auto retired_configured_callback = state->configured_tick_callback.exchange(
        {}, std::memory_order_acq_rel);
    lifecycle_lock.unlock();
    if (called_by_active_tick_callback) return false;
    return !endpoint || endpoint->DrainUntil(deadline);
}

void Ue5Adapter::OnGameTick(double delta_seconds) noexcept {
    const auto state = state_;
    const auto entry_epoch = state->lifecycle_epoch.load(std::memory_order_acquire);
    if (!state->started.load(std::memory_order_acquire)) return;
    const DWORD current = GetCurrentThreadId();
    {
        std::scoped_lock lock(state->mutex);
        if (!state->started.load(std::memory_order_acquire) ||
            state->lifecycle_epoch.load(std::memory_order_acquire) != entry_epoch) {
            return;
        }
        DWORD expected{};
        if (!state->game_thread_id.compare_exchange_strong(
                expected, current, std::memory_order_acq_rel, std::memory_order_acquire) &&
            expected != current) {
            state->rejected_thread_ticks.fetch_add(1, std::memory_order_relaxed);
            return;
        }
        const auto sequence = state->tick_sequence.fetch_add(1, std::memory_order_acq_rel) + 1;
        state->RefreshDeferredResolution(sequence, state);
        state->RefreshWorld(sequence);
        state->RefreshObjects();
        state->ExpireStreamingOverride();
        state->RefreshAhudBindingLocked();
    }
    const auto endpoint = state->callback_endpoint.load(std::memory_order_acquire);
    if (!endpoint) return;
    auto callback = endpoint->Acquire();
    if (!callback || !state->started.load(std::memory_order_acquire) ||
        state->lifecycle_epoch.load(std::memory_order_acquire) != entry_epoch) {
        return;
    }
    const ActiveTickCallbackScope callback_scope(state.get());
    try {
        callback.Invoke(delta_seconds);
    } catch (...) {
    }
}

void Ue5Adapter::OnProcessEvent(
    const std::uintptr_t object,
    const std::uintptr_t function,
    void* const parameters,
    const ProcessEventInvoker& process_event) noexcept {
    const auto state = state_;
    state->DispatchAhudFrame(object, function, parameters, process_event);
}

void Ue5Adapter::OnProcessEventPre(
    const std::uintptr_t object, const std::uintptr_t function,
    void* const parameters) noexcept {
    const auto state = state_;
    // Keep the original ProcessEvent contract: only the game thread reaches
    // endpoint subscribers.  Besides preserving AHUD/plugin behavior, this
    // avoids running a subscriber snapshot on every worker-thread invocation.
    if (GetCurrentThreadId() != state->game_thread_id.load(std::memory_order_acquire)) {
        return;
    }


    const auto endpoint = state->process_event_endpoint.load(std::memory_order_acquire);
    if (endpoint) endpoint->Dispatch(object, function, parameters);
}

bool Ue5Adapter::Started() const noexcept {
    const auto state = state_;
    return state->started.load(std::memory_order_acquire);
}

DWORD Ue5Adapter::GameThreadId() const noexcept {
    const auto state = state_;
    return state->game_thread_id.load(std::memory_order_acquire);
}

std::uint64_t Ue5Adapter::TickSequence() const noexcept {
    const auto state = state_;
    return state->tick_sequence.load(std::memory_order_acquire);
}

std::uint64_t Ue5Adapter::RejectedThreadTicks() const noexcept {
    const auto state = state_;
    return state->rejected_thread_ticks.load(std::memory_order_acquire);
}

bool Ue5Adapter::AhudBindingReady() const noexcept {
    const auto state = state_;
    return state->ahud_binding.load(std::memory_order_acquire) != nullptr;
}

std::uint64_t Ue5Adapter::AhudFrameCount() const noexcept {
    const auto state = state_;
    return state->ahud_frame_count.load(std::memory_order_acquire);
}

std::uint64_t Ue5Adapter::AhudProcessEventCallCount() const noexcept {
    const auto state = state_;
    return state->ahud_process_event_call_count.load(std::memory_order_acquire);
}

ProfileResolutionSnapshot Ue5Adapter::Resolution() const {
    const auto state = state_;
    std::scoped_lock lock(state->mutex);
    return state->resolution;
}

std::uint64_t Ue5Adapter::ResolutionRevision() const noexcept {
    const auto state = state_;
    return state ? state->resolution_revision.load(std::memory_order_acquire) : 0;
}

}  // namespace backlane
