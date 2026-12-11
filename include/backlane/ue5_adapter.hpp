#pragma once

#include "backlane/adapter_service_registry.hpp"
#include "backlane/sdk/backlane_sdk.h"
#include "backlane/symbol_resolver.hpp"
#include "backlane/ue5_object_lookup.hpp"
#include "backlane/ue5_process_event.hpp"

#include <Windows.h>

#include <array>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>

namespace backlane {

class Ue5Adapter final {
public:
    using TickCallback = std::function<void(double)>;
    // Invocation boundary for the separately verified generic UE5 ProcessEvent capability.
    // Tests inject this seam; production derives it from the active Profile and ABI validator.
    // It must never fall back to a Pawn vtable slot.
    using ProcessEventInvoker = Ue5ProcessEventInvoker;
    using ObjectLookup = Ue5ObjectLookup;

    Ue5Adapter(
        BuildFingerprint fingerprint,
        BuildProfile profile,
        ProfileResolutionSnapshot resolution,
        std::shared_ptr<const SymbolMemory> memory,
        AdapterServiceRegistry& services = ProcessAdapterServices(),
        FeatureLayoutValidatorRegistry feature_layout_validators = {},
        // Mutation services remain default-deny until the current module's ABI
        // and reflection validators supply an invocation bridge.
        ProcessEventInvoker process_event_invoker = {},
        ObjectLookup object_lookup = {});
    ~Ue5Adapter();

    Ue5Adapter(const Ue5Adapter&) = delete;
    Ue5Adapter& operator=(const Ue5Adapter&) = delete;

    [[nodiscard]] bool Start(
        bool framework_hook_ready,
        bool ahud_hook_ready = false,
        bool process_event_hook_ready = false);
    // Republishes services after framework hooks only came up later than Start. Every flag
    // may only turn from false to true, and already published tables stay untouched, so this
    // is safe to call repeatedly instead of restarting the adapter (which would revoke and
    // republish every service table and disturb loaded plugins).
    [[nodiscard]] bool AttachHooks(
        bool framework_hook_ready,
        bool process_event_hook_ready,
        bool actor_process_event_ready);
    // Closes cached service tables, detaches callbacks, and revokes registry
    // entries before draining state/callback work. Callback target destruction
    // is deferred off the lifecycle caller. A false result keeps the generation
    // in stopping state until a later successful Stop call.
    bool Stop(
        std::chrono::milliseconds timeout = std::chrono::seconds(5)) noexcept;
    void SetTickCallback(TickCallback callback);
    // Removes the callback immediately, then waits for already-entered game
    // ticks. A finite timeout returns false while the callback is still in
    // flight; the callback has nevertheless been detached and will not be
    // entered by a later tick. Target destruction is deferred off the caller.
    bool ClearTickCallback(
        std::chrono::milliseconds timeout = std::chrono::milliseconds::max()) noexcept;
    void OnGameTick(double delta_seconds) noexcept;
    // Called by the shared UObject ProcessEvent detour after the original
    // function completes. Damage capture uses the exact native
    // CharacterOnDamaged broadcast and never enters through this broad hook.
    void OnProcessEvent(
        std::uintptr_t object,
        std::uintptr_t function,
        void* parameters,
        const ProcessEventInvoker& process_event) noexcept;
    void OnProcessEventPre(
        std::uintptr_t object, std::uintptr_t function,
        void* parameters) noexcept;

    [[nodiscard]] bool Started() const noexcept;
    [[nodiscard]] DWORD GameThreadId() const noexcept;
    [[nodiscard]] std::uint64_t TickSequence() const noexcept;
    [[nodiscard]] std::uint64_t RejectedThreadTicks() const noexcept;
    [[nodiscard]] bool AhudBindingReady() const noexcept;
    [[nodiscard]] std::uint64_t AhudFrameCount() const noexcept;
    [[nodiscard]] std::uint64_t AhudProcessEventCallCount() const noexcept;
    [[nodiscard]] ProfileResolutionSnapshot Resolution() const;
    [[nodiscard]] std::uint64_t ResolutionRevision() const noexcept;

private:
    struct State;
    // A game tick may still be unwinding after the public adapter owner is
    // released. Each entry point takes a local shared owner before touching
    // State so teardown cannot invalidate the callback's bookkeeping.
    std::shared_ptr<State> state_;
};

}  // namespace backlane
