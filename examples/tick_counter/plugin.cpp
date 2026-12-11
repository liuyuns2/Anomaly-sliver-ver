#include "backlane/sdk/cpp.hpp"

#include <cstdio>

namespace {

const BacklaneUiServiceV1* g_ui{};
unsigned long long g_ticks{};

BacklaneStatusV1 BACKLANE_CALL Load(const BacklaneHostApiV1* host, void** context) {
    const auto ui = backlane::sdk::Host(host).Query<BacklaneUiServiceV1>(
        BACKLANE_UI_SERVICE_V1_ID, BACKLANE_UI_SERVICE_V1_VERSION);
    if (!ui) return {BACKLANE_STATUS_V1_UNAVAILABLE, 0, {}};
    g_ui = ui.get();
    *context = &g_ticks;
    return backlane::sdk::Ok();
}

BacklaneStatusV1 BACKLANE_CALL Start(void*) { return backlane::sdk::Ok(); }
BacklaneStatusV1 BACKLANE_CALL Stop(void*, std::uint32_t) { return backlane::sdk::Ok(); }

void BACKLANE_CALL Unload(void*) {
    g_ui = nullptr;
    g_ticks = 0;
}

void BACKLANE_CALL Update(void*, double) { ++g_ticks; }

void BACKLANE_CALL Draw(void*, const BacklaneUiServiceV1* ui) {
    if (ui == nullptr) ui = g_ui;
    int open = 1;
    backlane::sdk::UiWindow window(ui, "Game Tick Counter", &open);
    if (!window) return;
    char text[96]{};
    std::snprintf(text, sizeof(text), "Validated game-thread ticks: %llu", g_ticks);
    ui->text(ui->user, backlane::sdk::StringView(text));
}

}  // namespace

BACKLANE_SDK_EXPORT BacklaneStatusV1 BACKLANE_CALL BacklanePluginEntryV1(
    BacklanePluginDescriptorV1* descriptor) {
    if (descriptor == nullptr || descriptor->struct_size < sizeof(*descriptor)) {
        return {BACKLANE_STATUS_V1_INVALID_ARGUMENT, 0, {}};
    }
    *descriptor = {
        sizeof(*descriptor), BACKLANE_PLUGIN_API_V1_MAJOR, BACKLANE_PLUGIN_API_V1_MINOR,
        backlane::sdk::StringView("backlane.tick-counter"),
        backlane::sdk::StringView("Game Tick Counter"),
        backlane::sdk::StringView("Backlane"), backlane::sdk::StringView("1.0.0"),
        Load, Start, Stop, Unload, Update, Draw};
    return backlane::sdk::Ok();
}
