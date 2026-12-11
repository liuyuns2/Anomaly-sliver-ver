#pragma once

#include "backlane/pattern_service.hpp"
#include "backlane/plugin_scope.hpp"
#include "backlane/sdk/services/interop.h"
#include "backlane/sdk/services/platform.h"
#include "backlane/sdk/services/game_lifecycle.h"

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <string>
#include <string_view>

namespace backlane {

class HookBackend;

struct ScopedPluginServiceOwner final {
    std::shared_ptr<PluginScope> scope;
    std::filesystem::path state_directory;
    std::filesystem::path configuration_directory;
};

struct ScopedPlatformResourceCounts final {
    std::size_t configs{};
    std::size_t self_tests{};
    std::size_t tasks{};
    std::size_t commands{};
    std::size_t notifications{};
    std::size_t hooks{};
    std::size_t patches{};
};

struct ScopedPlatformDiagnosticsView final {
    std::size_t ledger_resources{};
    ScopedPlatformResourceCounts resources;
    std::size_t queued_tasks{};
    std::uint64_t callback_calls{};
    std::uint64_t callback_faults{};
    std::uint64_t slow_callbacks{};
};

enum class ScopedPlatformRevokePhase : std::uint8_t {
    PreStop,
    Final,
};

struct ScopedGameStopCleanup final {
    std::shared_ptr<PluginScope> scope;
    BacklaneGameStopCleanupV1 callback{};
    void* callback_user{};
};

// Host-owned service implementation for one PluginManager.  The SDK tables are
// per-plugin views, but their records live here so a resource can be revoked by
// the PluginScope ledger before an old DLL generation is released.
class ScopedPlatformServices final {
public:
    class Impl;

    ScopedPlatformServices(
        CoreMemoryServices memory_services,
        std::shared_ptr<ResourceLedger> ledger);
    ScopedPlatformServices(
        CoreMemoryServices memory_services,
        std::shared_ptr<ResourceLedger> ledger,
        std::unique_ptr<HookBackend> hook_backend);
    ~ScopedPlatformServices();

    ScopedPlatformServices(const ScopedPlatformServices&) = delete;
    ScopedPlatformServices& operator=(const ScopedPlatformServices&) = delete;

    [[nodiscard]] BacklaneStatusV1 RegisterConfigSchema(
        const ScopedPluginServiceOwner& owner,
        std::string_view schema_id,
        std::uint32_t schema_version,
        BacklaneByteSpanV1 schema_json,
        BacklaneGenerationHandleV1* handle) noexcept;
    [[nodiscard]] BacklaneStatusV1 UnregisterConfigSchema(
        const ScopedPluginServiceOwner& owner, BacklaneGenerationHandleV1 handle) noexcept;
    [[nodiscard]] BacklaneStatusV1 ReadConfig(
        const ScopedPluginServiceOwner& owner,
        std::string_view schema_id,
        std::uint32_t* schema_version,
        BacklaneMutableByteSpanV1 destination,
        std::size_t* inout_size) noexcept;
    [[nodiscard]] BacklaneStatusV1 WriteConfig(
        const ScopedPluginServiceOwner& owner,
        std::string_view schema_id,
        std::uint32_t schema_version,
        BacklaneByteSpanV1 document) noexcept;
    [[nodiscard]] BacklaneStatusV1 MigrateConfig(
        const ScopedPluginServiceOwner& owner,
        std::string_view schema_id,
        BacklaneConfigMigrationV1 migration,
        void* migration_user) noexcept;

    [[nodiscard]] BacklaneStatusV1 ReadStorage(
        const ScopedPluginServiceOwner& owner,
        std::string_view relative_path,
        BacklaneMutableByteSpanV1 destination,
        std::size_t* inout_size) noexcept;
    [[nodiscard]] BacklaneStatusV1 WriteStorage(
        const ScopedPluginServiceOwner& owner,
        std::string_view relative_path,
        BacklaneByteSpanV1 source) noexcept;
    [[nodiscard]] BacklaneStatusV1 RemoveStorage(
        const ScopedPluginServiceOwner& owner, std::string_view relative_path) noexcept;

    [[nodiscard]] BacklaneStatusV1 RuntimeInfo(
        const ScopedPluginServiceOwner& owner, BacklaneRuntimeInfoV1* snapshot) noexcept;
    [[nodiscard]] BacklaneStatusV1 RuntimeVersion(
        char* destination, std::size_t* inout_size) noexcept;

    [[nodiscard]] BacklaneStatusV1 RegisterSelfTest(
        const ScopedPluginServiceOwner& owner,
        std::string_view id,
        BacklaneDiagnosticSelfTestV1 callback,
        void* callback_user,
        BacklaneGenerationHandleV1* handle) noexcept;
    [[nodiscard]] BacklaneStatusV1 UnregisterSelfTest(
        const ScopedPluginServiceOwner& owner, BacklaneGenerationHandleV1 handle) noexcept;
    [[nodiscard]] BacklaneStatusV1 RunSelfTest(
        const ScopedPluginServiceOwner& owner,
        std::string_view id,
        BacklaneMutableByteSpanV1 destination,
        std::size_t* inout_size) noexcept;
    [[nodiscard]] BacklaneStatusV1 DiagnosticsSnapshot(
        const ScopedPluginServiceOwner& owner,
        BacklaneMutableByteSpanV1 destination,
        std::size_t* inout_size) noexcept;
    // Host-only typed view used by the manager, pipe, and UI. It never calls
    // plugin code and is safe to collect while worker callbacks are queued.
    [[nodiscard]] ScopedPlatformDiagnosticsView Snapshot(
        const ScopedPluginServiceOwner& owner) const noexcept;

    [[nodiscard]] BacklaneStatusV1 Schedule(
        const ScopedPluginServiceOwner& owner,
        std::uint32_t delay_milliseconds,
        BacklaneTaskCallbackV1 callback,
        void* callback_user,
        BacklaneGenerationHandleV1* handle) noexcept;
    // Host-only identity check for callbacks dispatched by backlane.scheduler.
    [[nodiscard]] bool IsWorkerThread() const noexcept;
    [[nodiscard]] BacklaneStatusV1 CancelTask(
        const ScopedPluginServiceOwner& owner, BacklaneGenerationHandleV1 handle) noexcept;

    [[nodiscard]] BacklaneStatusV1 RegisterGameStopCleanup(
        const ScopedPluginServiceOwner& owner, BacklaneGameStopCleanupV1 callback,
        void* callback_user, BacklaneGenerationHandleV1* handle) noexcept;
    [[nodiscard]] BacklaneStatusV1 UnregisterGameStopCleanup(
        const ScopedPluginServiceOwner& owner, BacklaneGenerationHandleV1 handle) noexcept;
    // Only after Freeze + BeginStop. Copied records keep the generation alive
    // independently of the manager while a timed-out Game invocation completes.
    [[nodiscard]] std::vector<ScopedGameStopCleanup> GameStopCleanups(
        const ScopedPluginServiceOwner& owner) const;

    [[nodiscard]] BacklaneStatusV1 RegisterCommand(
        const ScopedPluginServiceOwner& owner,
        std::string_view name,
        std::string_view description,
        BacklaneCommandCallbackV1 callback,
        void* callback_user,
        BacklaneGenerationHandleV1* handle) noexcept;
    [[nodiscard]] BacklaneStatusV1 UnregisterCommand(
        const ScopedPluginServiceOwner& owner, BacklaneGenerationHandleV1 handle) noexcept;
    [[nodiscard]] BacklaneStatusV1 InvokeCommand(
        const ScopedPluginServiceOwner& owner,
        std::string_view name,
        std::string_view arguments,
        BacklaneMutableByteSpanV1 destination,
        std::size_t* inout_size) noexcept;

    [[nodiscard]] BacklaneStatusV1 PostNotification(
        const ScopedPluginServiceOwner& owner,
        BacklaneNotificationSeverityV1 severity,
        std::string_view title,
        std::string_view body,
        std::uint32_t timeout_milliseconds,
        BacklaneGenerationHandleV1* handle) noexcept;
    [[nodiscard]] BacklaneStatusV1 DismissNotification(
        const ScopedPluginServiceOwner& owner, BacklaneGenerationHandleV1 handle) noexcept;

    [[nodiscard]] BacklaneStatusV1 ResolveSignature(
        const ScopedPluginServiceOwner& owner,
        std::string_view module_name,
        std::string_view section_name,
        std::string_view pattern,
        std::uintptr_t* address,
        bool allow_recovery_io = true) noexcept;
    [[nodiscard]] BacklaneStatusV1 ResolveSignatures(
        const ScopedPluginServiceOwner& owner,
        std::string_view module_name,
        std::string_view section_name,
        const BacklaneStringViewV1* patterns,
        std::uint32_t count,
        std::uint32_t* status_codes,
        std::uintptr_t* addresses,
        bool allow_recovery_io = true) noexcept;
    [[nodiscard]] BacklaneStatusV1 ResolveSignatureLayout(
        const ScopedPluginServiceOwner& owner,
        const BacklaneSignatureLayoutRequestV2* request,
        std::uintptr_t* addresses, std::uint32_t address_count,
        std::uint32_t* offsets, std::uint32_t offset_count,
        bool allow_recovery_io = true) noexcept;
    [[nodiscard]] BacklaneStatusV1 CreateHook(
        const ScopedPluginServiceOwner& owner,
        const BacklaneHookRequestV1* request,
        std::uintptr_t* original,
        BacklaneGenerationHandleV1* handle) noexcept;
    [[nodiscard]] BacklaneStatusV1 ReleaseHook(
        const ScopedPluginServiceOwner& owner, BacklaneGenerationHandleV1 handle) noexcept;
    [[nodiscard]] BacklaneStatusV1 BeginHookCallback(
        const ScopedPluginServiceOwner& owner,
        BacklaneGenerationHandleV1 hook,
        BacklaneGenerationHandleV1* callback_lease) noexcept;
    [[nodiscard]] BacklaneStatusV1 EndHookCallback(
        const ScopedPluginServiceOwner& owner,
        BacklaneGenerationHandleV1 callback_lease) noexcept;
    [[nodiscard]] BacklaneStatusV1 ApplyPatch(
        const ScopedPluginServiceOwner& owner,
        std::uintptr_t address,
        BacklaneByteSpanV1 replacement,
        std::string_view label,
        BacklaneGenerationHandleV1* handle) noexcept;
    [[nodiscard]] BacklaneStatusV1 ReleasePatch(
        const ScopedPluginServiceOwner& owner, BacklaneGenerationHandleV1 handle) noexcept;

    // PreStop is the host fallback after an on_stop lifecycle callback had a
    // chance to release its own hooks. It releases non-config platform records;
    // Final revokes every remaining scoped resource before on_unload. A failed
    // hook drain/removal leaves its record intact so the caller can quarantine
    // the generation instead of unmapping its DLL.
    [[nodiscard]] bool RevokeScope(
        const ScopedPluginServiceOwner& owner,
        std::chrono::steady_clock::time_point deadline,
        ScopedPlatformRevokePhase phase = ScopedPlatformRevokePhase::Final) noexcept;

private:
    std::unique_ptr<Impl> impl_;
};

}  // namespace backlane
