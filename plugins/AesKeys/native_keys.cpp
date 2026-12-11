#include "native_keys.hpp"
#include <windows.h>

namespace aes_keys {
namespace {
// Verified Windows x64 native ABI: no UObject, reflected parameters or game
// layout is shared across the SDK. The engine's TryGetKey takes its own lock.
// Keep SEH in a leaf without C++ unwinding; a native fault disables this provider.
int QueryNative(std::uintptr_t manager, std::uintptr_t lookup, const Guid* guid, Key* key) noexcept {
    __try {
        return reinterpret_cast<bool(__fastcall*)(std::uintptr_t, const Guid*, Key*)>(lookup)(manager, guid, key) ? 1 : 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) { return -1; }
}
} // namespace
bool NativeKeys::Load(const BacklaneHostApiV1* api) {
    manager_ = try_get_ = 0; error_.clear();
    try {
        const backlane::sdk::Host host(api);
        const auto profile = backlane::sdk::LoadProfile(host, "compatibility.profile.json",
            {"sp", "SilverPalaceClient-Win64-Shipping.exe", ".std", "ue-encryption-key-query-v1"});
        if (!profile) { error_ = profile.error(); return false; }
        const auto core = host.Query<BacklaneCoreServiceV1>(BACKLANE_CORE_SERVICE_V1_ID);
        const auto signatures = host.Query<BacklaneSignatureServiceV1>(BACKLANE_SIGNATURE_SERVICE_V1_ID);
        const auto get = backlane::sdk::ResolveProfileSymbol(signatures.get(), core.get(), profile.value(), "manager-get");
        const auto lookup = backlane::sdk::ResolveProfileSymbol(signatures.get(), core.get(), profile.value(), "try-get-key");
        if (!get || !lookup) { error_ = !get ? get.error : lookup.error; return false; }
        // The game's singleton getter reads loader TLS for MSVC static guards.
        // Runtime Worker threads can lack that game's custom TLS initialization.
        // Decode its verified global LEA instead, and require an initialized guard;
        // never run the constructor or touch an uninitialized native lock.
        std::array<std::uint8_t, 7> lea{};
        const auto lea_at = get.address + profile.value().Value("manager.addressInstruction", 128);
        std::array<std::uint8_t, 6> guard_instruction{};
        const auto guard_at = get.address + profile.value().Value("manager.guardInstruction", 128);
        if (!backlane::sdk::Succeeded(core->read_memory(core->user, lea_at, {lea.data(), lea.size()})) ||
            lea[0] != 0x48 || lea[1] != 0x8d || lea[2] != 0x05 ||
            !backlane::sdk::Succeeded(core->read_memory(core->user, guard_at, {guard_instruction.data(), guard_instruction.size()})) ||
            guard_instruction[0] != 0x39 || guard_instruction[1] != 0x05) {
            error_ = "singleton address/initialization instructions do not match"; return false;
        }
        std::int32_t displacement{}, guard_displacement{}, guard{};
        std::memcpy(&displacement, lea.data() + 3, sizeof(displacement));
        std::memcpy(&guard_displacement, guard_instruction.data() + 2, sizeof(guard_displacement));
        const auto manager = lea_at + lea.size() + displacement;
        const auto guard_address = guard_at + guard_instruction.size() + guard_displacement;
        if (!backlane::sdk::Succeeded(core->read_memory(core->user, guard_address,
                {reinterpret_cast<std::uint8_t*>(&guard), sizeof(guard)})) || guard >= -1) {
            error_ = "native encryption key manager is not initialized"; return false;
        }
        manager_ = manager; try_get_ = lookup.address;
        return true;
    } catch (const std::exception& e) { error_ = e.what(); return false; }
}
bool NativeKeys::Query(const Guid& guid, Key& key) noexcept {
    if (!manager_ || !try_get_) return false;
    const auto result = QueryNative(manager_, try_get_, &guid, &key);
    if (result < 0) {
        manager_ = try_get_ = 0;
        // Error text is an external diagnostic value; the UI supplies its localized label.
        try { error_ = "native encryption key query faulted; collection disabled"; } catch (...) {}
    }
    return result > 0;
}
} // namespace aes_keys
