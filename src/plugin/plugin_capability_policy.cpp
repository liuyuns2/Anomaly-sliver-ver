#include "backlane/plugin_capability_policy.hpp"

#include <algorithm>
#include <array>

namespace backlane {
namespace {

struct ServiceCapabilityMapping {
    std::string_view service;
    std::string_view capability;
};

constexpr std::array<std::string_view, 33> kKnownCapabilities{
    "mcp",
    "mods",
    "commands",
    "configuration",
    "diagnostics",
    "entity-esp",
    "ipc",
    "game-events",
    "interop-hook",
    "interop-patch",
    "interop-signature",
    "memory-read",
    "memory-write",

















    "notifications",
    "runtime-info",
    "scheduler",
    "storage",
    "input",
    "ui-font",
    "ui-overlay",
    "ui-texture",
    "ui-window",
    "ue5-build",
    "ue5-ahud",
    "ue5-names",
    "ue5-objects",
    "ue5-world",
    "ue5-streaming-source",
    "ue5-assets",
    "ui",
    "json",
    "websocket",
    "web",
};

constexpr std::array<ServiceCapabilityMapping, 35> kServiceCapabilities{{
    {"backlane.mcp", "mcp"},
    {"backlane.mods", "mods"},
    {"backlane.plugin-state", "configuration"},
    {"backlane.config", "configuration"},
    {"backlane.storage", "storage"},
    {"backlane.runtime-info", "runtime-info"},
    {"backlane.diagnostics", "diagnostics"},
    {"backlane.scheduler", "scheduler"},
    {"backlane.game-lifecycle", "game-events"},
    {"backlane.ipc", "ipc"},
    {"backlane.websocket", "websocket"},
    {"backlane.web", "web"},
    {"backlane.commands", "commands"},
    {"backlane.notifications", "notifications"},
    {"backlane.interop.signature", "interop-signature"},
    {"backlane.interop.hook", "interop-hook"},
    {"backlane.interop.patch", "interop-patch"},
    {"backlane.ui", "ui"},
    {"backlane.localization", "ui"},
    {"backlane.window", "ui-window"},
    {"backlane.font", "ui-font"},
    {"backlane.texture", "ui-texture"},
    {"backlane.texture.gpu", "ui-texture"},
    {"backlane.input", "input"},
    {"backlane.json", "json"},
    {"backlane.profile", "json"},
    {"backlane.ue5.build", "ue5-build"},
    {"backlane.ue5.ahud", "ue5-ahud"},
    {"backlane.ue5.framework", "game-events"},
    {"backlane.ue5.process-event", "game-events"},
    {"backlane.ue5.names", "ue5-names"},
    {"backlane.ue5.objects", "ue5-objects"},
    {"backlane.ue5.world", "ue5-world"},
    {"backlane.ue5.streaming-source", "ue5-streaming-source"},
    {"backlane.ue5.assets", "ue5-assets"},

















}};

[[nodiscard]] bool IsKnownCapability(const std::string_view capability) noexcept {
    return std::ranges::find(kKnownCapabilities, capability) != kKnownCapabilities.end();
}

[[nodiscard]] const ServiceCapabilityMapping* FindServiceCapability(
    const std::string_view service) noexcept {
    const auto found = std::ranges::find(
        kServiceCapabilities, service, &ServiceCapabilityMapping::service);
    return found == kServiceCapabilities.end() ? nullptr : &*found;
}

}  // namespace

bool PluginCapabilityGrant::HasCapability(const std::string_view capability) const noexcept {
    return std::ranges::find(capabilities_, capability) != capabilities_.end();
}

PluginServiceAuthorization PluginCapabilityGrant::AuthorizeService(
    const std::string_view service_id) const noexcept {
    if (service_id == "backlane.core") return {true, {}};
    const ServiceCapabilityMapping* mapping = FindServiceCapability(service_id);
    if (mapping == nullptr) return {false, {}};
    return {HasCapability(mapping->capability), mapping->capability};
}

PluginServiceAuthorization PluginCapabilityGrant::AuthorizeRawMemory(
    const std::string_view capability) const noexcept {
    constexpr std::string_view kMemoryReadCapability = "memory-read";
    constexpr std::string_view kMemoryWriteCapability = "memory-write";
    const std::string_view required_capability = capability == kMemoryReadCapability
        ? kMemoryReadCapability
        : capability == kMemoryWriteCapability ? kMemoryWriteCapability : std::string_view{};
    if (required_capability.empty()) return {false, {}};
    return {HasCapability(required_capability), required_capability};
}

PluginCapabilityGrant ResolvePluginCapabilityGrant(const PluginManifest* manifest) {
    PluginCapabilityGrant grant;
    if (manifest == nullptr ||
        manifest->schema_version != kLatestPluginManifestSchemaVersion) {
        grant.enforceable_ = false;
        return grant;
    }

    const auto add_capability = [&grant](const std::string_view capability) {
        if (!grant.HasCapability(capability)) grant.capabilities_.emplace_back(capability);
    };

    for (const std::string& capability : manifest->capabilities) {
        if (IsKnownCapability(capability)) {
            add_capability(capability);
        } else {
            grant.audits_.push_back({
                PluginCapabilityAuditCode::UnknownCapability,
                capability,
                {},
            });
        }
    }

    for (const PluginServiceRequirement& service : manifest->services) {
        if (service.optional || service.id == "backlane.core") continue;
        const ServiceCapabilityMapping* mapping = FindServiceCapability(service.id);
        if (mapping == nullptr) {
            grant.enforceable_ = false;
            grant.audits_.push_back({
                PluginCapabilityAuditCode::RequiredServiceMissingMapping,
                {}, service.id,
            });
        } else if (!grant.HasCapability(mapping->capability)) {
            grant.enforceable_ = false;
            grant.audits_.push_back({
                PluginCapabilityAuditCode::RequiredServiceMissingCapability,
                std::string(mapping->capability), service.id,
            });
        }
    }
    if (std::ranges::any_of(grant.audits_, [](const PluginCapabilityAudit& audit) {
            return audit.code == PluginCapabilityAuditCode::UnknownCapability;
        })) {
        grant.enforceable_ = false;
    }
    return grant;
}

}  // namespace backlane
