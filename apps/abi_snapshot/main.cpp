#include "backlane/sdk/backlane_sdk.h"

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <fcntl.h>
#include <fstream>
#include <initializer_list>
#include <iostream>
#include <io.h>
#include <iterator>
#include <string>
#include <string_view>
#include <utility>

#if !defined(_WIN32) || !defined(_WIN64)
#error "The SDK ABI snapshot is defined for Windows x64"
#endif

namespace {

struct Field final {
    std::string_view name;
    std::size_t offset;
};

void AppendJsonString(std::string& output, const std::string_view value) {
    constexpr char hex[] = "0123456789abcdef";
    output.push_back('"');
    for (const char character : value) {
        switch (character) {
        case '"': output.append("\\\""); break;
        case '\\': output.append("\\\\"); break;
        case '\b': output.append("\\b"); break;
        case '\f': output.append("\\f"); break;
        case '\n': output.append("\\n"); break;
        case '\r': output.append("\\r"); break;
        case '\t': output.append("\\t"); break;
        default: {
            const auto byte = static_cast<unsigned char>(character);
            if (byte < 0x20u) {
                output.append("\\u00");
                output.push_back(hex[(byte >> 4u) & 0x0fu]);
                output.push_back(hex[byte & 0x0fu]);
            } else {
                output.push_back(character);
            }
            break;
        }
        }
    }
    output.push_back('"');
}

void AppendUnsigned(std::string& output, const std::uint64_t value) {
    output.append(std::to_string(value));
}

void AppendStruct(
    std::string& output,
    const std::string_view name,
    const std::size_t size,
    const std::size_t alignment,
    const std::initializer_list<Field> fields,
    const bool last) {
    output.append("    ");
    AppendJsonString(output, name);
    output.append(": {\n      \"size\": ");
    AppendUnsigned(output, size);
    output.append(",\n      \"alignment\": ");
    AppendUnsigned(output, alignment);
    output.append(",\n      \"offsets\": {\n");
    auto iterator = fields.begin();
    while (iterator != fields.end()) {
        output.append("        ");
        AppendJsonString(output, iterator->name);
        output.append(": ");
        AppendUnsigned(output, iterator->offset);
        ++iterator;
        output.append(iterator == fields.end() ? "\n" : ",\n");
    }
    output.append("      }\n    }");
    output.append(last ? "\n" : ",\n");
}

void AppendEnum(
    std::string& output,
    const std::string_view name,
    const std::size_t size,
    const std::size_t alignment,
    const std::initializer_list<std::pair<std::string_view, std::int64_t>> values,
    const bool last) {
    output.append("    ");
    AppendJsonString(output, name);
    output.append(": {\n      \"size\": ");
    AppendUnsigned(output, size);
    output.append(",\n      \"alignment\": ");
    AppendUnsigned(output, alignment);
    output.append(",\n      \"values\": {\n");
    auto iterator = values.begin();
    while (iterator != values.end()) {
        output.append("        ");
        AppendJsonString(output, iterator->first);
        output.append(": ");
        output.append(std::to_string(iterator->second));
        ++iterator;
        output.append(iterator == values.end() ? "\n" : ",\n");
    }
    output.append("      }\n    }");
    output.append(last ? "\n" : ",\n");
}

void AppendService(
    std::string& output,
    const std::string_view id,
    const std::uint32_t version,
    const std::string_view table,
    const bool last) {
    output.append("    { \"id\": ");
    AppendJsonString(output, id);
    output.append(", \"version\": ");
    AppendUnsigned(output, version);
    output.append(", \"table\": ");
    AppendJsonString(output, table);
    output.append(last ? " }\n" : " },\n");
}

std::string BuildSnapshot() {
    static_assert(sizeof(void*) == 8u);
    static_assert(sizeof(std::size_t) == 8u);
    static_assert(sizeof(std::uintptr_t) == 8u);

    std::string output;
    output.reserve(12'000u);
    output.append("{\n");
    output.append("  \"schema_version\": 1,\n");
    output.append("  \"target\": {\n");
    output.append("    \"os\": \"windows\",\n");
    output.append("    \"architecture\": \"x86_64\",\n");
    output.append("    \"calling_convention\": \"cdecl\",\n");
    output.append("    \"pointer_size\": 8,\n");
    output.append("    \"size_t_size\": 8\n");
    output.append("  },\n");
    output.append("  \"constants\": {\n");
    output.append("    \"BACKLANE_SDK_VERSION_MAJOR\": ");
    AppendUnsigned(output, BACKLANE_SDK_VERSION_MAJOR);
    output.append(",\n    \"BACKLANE_SDK_VERSION_MINOR\": ");
    AppendUnsigned(output, BACKLANE_SDK_VERSION_MINOR);
    output.append(",\n    \"BACKLANE_SDK_VERSION_PATCH\": ");
    AppendUnsigned(output, BACKLANE_SDK_VERSION_PATCH);
    output.append(",\n    \"BACKLANE_SDK_VERSION_STRING\": ");
    AppendJsonString(output, BACKLANE_SDK_VERSION_STRING);
    output.append(",\n    \"BACKLANE_PLUGIN_API_V1_MAJOR\": ");
    AppendUnsigned(output, BACKLANE_PLUGIN_API_V1_MAJOR);
    output.append(",\n    \"BACKLANE_PLUGIN_API_V1_MINOR\": ");
    AppendUnsigned(output, BACKLANE_PLUGIN_API_V1_MINOR);
    output.append(",\n    \"BACKLANE_PLUGIN_V1_ENTRY_NAME\": ");
    AppendJsonString(output, BACKLANE_PLUGIN_V1_ENTRY_NAME);
    output.append(",\n    \"BACKLANE_CORE_SERVICE_V1_VERSION\": ");
    AppendUnsigned(output, BACKLANE_CORE_SERVICE_V1_VERSION);
    output.append(",\n    \"BACKLANE_PLUGIN_STATE_SERVICE_V1_VERSION\": ");
    AppendUnsigned(output, BACKLANE_PLUGIN_STATE_SERVICE_V1_VERSION);
    output.append(",\n    \"BACKLANE_CONFIG_SERVICE_V1_VERSION\": ");
    AppendUnsigned(output, BACKLANE_CONFIG_SERVICE_V1_VERSION);
    output.append(",\n    \"BACKLANE_STORAGE_SERVICE_V1_VERSION\": ");
    AppendUnsigned(output, BACKLANE_STORAGE_SERVICE_V1_VERSION);
    output.append(",\n    \"BACKLANE_JSON_SERVICE_V1_VERSION\": ");
    AppendUnsigned(output, BACKLANE_JSON_SERVICE_V1_VERSION);
    output.append(",\n    \"BACKLANE_RUNTIME_INFO_SERVICE_V1_VERSION\": ");
    AppendUnsigned(output, BACKLANE_RUNTIME_INFO_SERVICE_V1_VERSION);
    output.append(",\n    \"BACKLANE_DIAGNOSTICS_SERVICE_V1_VERSION\": ");
    AppendUnsigned(output, BACKLANE_DIAGNOSTICS_SERVICE_V1_VERSION);
    output.append(",\n    \"BACKLANE_SCHEDULER_SERVICE_V1_VERSION\": ");
    AppendUnsigned(output, BACKLANE_SCHEDULER_SERVICE_V1_VERSION);
    output.append(",\n    \"BACKLANE_GAME_LIFECYCLE_SERVICE_V1_VERSION\": ");
    AppendUnsigned(output, BACKLANE_GAME_LIFECYCLE_SERVICE_V1_VERSION);
    output.append(",\n    \"BACKLANE_IPC_SERVICE_V1_VERSION\": ");
    AppendUnsigned(output, BACKLANE_IPC_SERVICE_V1_VERSION);
    output.append(",\n    \"BACKLANE_WEBSOCKET_SERVICE_V1_VERSION\": ");
    AppendUnsigned(output, BACKLANE_WEBSOCKET_SERVICE_V1_VERSION);
    output.append(",\n    \"BACKLANE_WEB_SERVICE_V1_VERSION\": ");
    AppendUnsigned(output, BACKLANE_WEB_SERVICE_V1_VERSION);
    output.append(",\n    \"BACKLANE_WEB_MAX_REQUEST_BYTES_V1\": ");
    AppendUnsigned(output, BACKLANE_WEB_MAX_REQUEST_BYTES_V1);
    output.append(",\n    \"BACKLANE_WEB_MAX_RESPONSE_BYTES_V1\": ");
    AppendUnsigned(output, BACKLANE_WEB_MAX_RESPONSE_BYTES_V1);
    output.append(",\n    \"BACKLANE_IPC_SCHEMA_HASH_V1_SIZE\": ");
    AppendUnsigned(output, BACKLANE_IPC_SCHEMA_HASH_V1_SIZE);
    output.append(",\n    \"BACKLANE_COMMANDS_SERVICE_V1_VERSION\": ");
    AppendUnsigned(output, BACKLANE_COMMANDS_SERVICE_V1_VERSION);
    output.append(",\n    \"BACKLANE_NOTIFICATIONS_SERVICE_V1_VERSION\": ");
    AppendUnsigned(output, BACKLANE_NOTIFICATIONS_SERVICE_V1_VERSION);
    output.append(",\n    \"BACKLANE_SIGNATURE_SERVICE_V1_VERSION\": ");
    AppendUnsigned(output, BACKLANE_SIGNATURE_SERVICE_V1_VERSION);
    output.append(",\n    \"BACKLANE_SIGNATURE_SERVICE_V2_VERSION\": ");
    AppendUnsigned(output, BACKLANE_SIGNATURE_SERVICE_V2_VERSION);
    output.append(",\n    \"BACKLANE_SIGNATURE_SERVICE_V3_VERSION\": ");
    AppendUnsigned(output, BACKLANE_SIGNATURE_SERVICE_V3_VERSION);
    output.append(",\n    \"BACKLANE_SIGNATURE_BATCH_MAX_PATTERNS_V3\": ");
    AppendUnsigned(output, BACKLANE_SIGNATURE_BATCH_MAX_PATTERNS_V3);
    output.append(",\n    \"BACKLANE_SIGNATURE_LAYOUT_MAX_FIELDS_V2\": ");
    AppendUnsigned(output, BACKLANE_SIGNATURE_LAYOUT_MAX_FIELDS_V2);
    output.append(",\n    \"BACKLANE_SIGNATURE_LAYOUT_MAX_WITNESSES_V2\": ");
    AppendUnsigned(output, BACKLANE_SIGNATURE_LAYOUT_MAX_WITNESSES_V2);
    output.append(",\n    \"BACKLANE_HOOK_SERVICE_V1_VERSION\": ");
    AppendUnsigned(output, BACKLANE_HOOK_SERVICE_V1_VERSION);
    output.append(",\n    \"BACKLANE_PATCH_SERVICE_V1_VERSION\": ");
    AppendUnsigned(output, BACKLANE_PATCH_SERVICE_V1_VERSION);
    output.append(",\n    \"BACKLANE_UI_SERVICE_V1_VERSION\": ");
    AppendUnsigned(output, BACKLANE_UI_SERVICE_V1_VERSION);
    output.append(",\n    \"BACKLANE_WINDOW_SERVICE_V1_VERSION\": ");
    AppendUnsigned(output, BACKLANE_WINDOW_SERVICE_V1_VERSION);
    output.append(",\n    \"BACKLANE_FONT_SERVICE_V1_VERSION\": ");
    AppendUnsigned(output, BACKLANE_FONT_SERVICE_V1_VERSION);
    output.append(",\n    \"BACKLANE_TEXTURE_SERVICE_V1_VERSION\": ");
    AppendUnsigned(output, BACKLANE_TEXTURE_SERVICE_V1_VERSION);
    output.append(",\n    \"BACKLANE_GPU_TEXTURE_SERVICE_V1_VERSION\": ");
    AppendUnsigned(output, BACKLANE_GPU_TEXTURE_SERVICE_V1_VERSION);
    output.append(",\n    \"BACKLANE_INPUT_SERVICE_V1_VERSION\": ");
    AppendUnsigned(output, BACKLANE_INPUT_SERVICE_V1_VERSION);
    output.append(",\n    \"BACKLANE_LOCALIZATION_SERVICE_V1_VERSION\": ");
    AppendUnsigned(output, BACKLANE_LOCALIZATION_SERVICE_V1_VERSION);
    output.append(",\n    \"BACKLANE_UE5_BUILD_SERVICE_V1_VERSION\": ");
    AppendUnsigned(output, BACKLANE_UE5_BUILD_SERVICE_V1_VERSION);
    output.append(",\n    \"BACKLANE_UE5_AHUD_SERVICE_V1_VERSION\": ");
    AppendUnsigned(output, BACKLANE_UE5_AHUD_SERVICE_V1_VERSION);
    output.append(",\n    \"BACKLANE_UE5_FRAMEWORK_SERVICE_V1_VERSION\": ");
    AppendUnsigned(output, BACKLANE_UE5_FRAMEWORK_SERVICE_V1_VERSION);
    output.append(",\n    \"BACKLANE_UE5_NAMES_SERVICE_V1_VERSION\": ");
    AppendUnsigned(output, BACKLANE_UE5_NAMES_SERVICE_V1_VERSION);
    output.append(",\n    \"BACKLANE_UE5_ASSETS_SERVICE_V1_VERSION\": ");
    AppendUnsigned(output, BACKLANE_UE5_ASSETS_SERVICE_V1_VERSION);
    output.append(",\n    \"BACKLANE_UE5_OBJECTS_SERVICE_V1_VERSION\": ");
    AppendUnsigned(output, BACKLANE_UE5_OBJECTS_SERVICE_V1_VERSION);
    output.append(",\n    \"BACKLANE_UE5_WORLD_SERVICE_V1_VERSION\": ");
    AppendUnsigned(output, BACKLANE_UE5_WORLD_SERVICE_V1_VERSION);




























































































































































    output.append("\n  },\n");

    output.append("  \"enums\": {\n");
    AppendEnum(output, "BacklaneWebContentTypeV1", sizeof(BacklaneWebContentTypeV1),
        alignof(BacklaneWebContentTypeV1),
        {{"BACKLANE_WEB_CONTENT_TYPE_V1_JSON", BACKLANE_WEB_CONTENT_TYPE_V1_JSON},
         {"BACKLANE_WEB_CONTENT_TYPE_V1_TEXT", BACKLANE_WEB_CONTENT_TYPE_V1_TEXT}}, false);
    AppendEnum(
        output,
        "BacklaneStatusCodeV1",
        sizeof(BacklaneStatusCodeV1),
        alignof(BacklaneStatusCodeV1),
        {{"BACKLANE_STATUS_V1_OK", BACKLANE_STATUS_V1_OK},
         {"BACKLANE_STATUS_V1_INVALID_ARGUMENT", BACKLANE_STATUS_V1_INVALID_ARGUMENT},
         {"BACKLANE_STATUS_V1_UNAVAILABLE", BACKLANE_STATUS_V1_UNAVAILABLE},
         {"BACKLANE_STATUS_V1_NOT_FOUND", BACKLANE_STATUS_V1_NOT_FOUND},
         {"BACKLANE_STATUS_V1_BUFFER_TOO_SMALL", BACKLANE_STATUS_V1_BUFFER_TOO_SMALL},
         {"BACKLANE_STATUS_V1_FAILED", BACKLANE_STATUS_V1_FAILED},
         {"BACKLANE_STATUS_V1_TIMEOUT", BACKLANE_STATUS_V1_TIMEOUT},
         {"BACKLANE_STATUS_V1_PERMISSION_DENIED", BACKLANE_STATUS_V1_PERMISSION_DENIED},
         {"BACKLANE_STATUS_V1_CONFLICT", BACKLANE_STATUS_V1_CONFLICT},
         {"BACKLANE_STATUS_V1_CANCELLED", BACKLANE_STATUS_V1_CANCELLED}},
        false);
    AppendEnum(
        output,
        "BacklaneFeatureStateV1",
        sizeof(BacklaneFeatureStateV1),
        alignof(BacklaneFeatureStateV1),
        {{"BACKLANE_FEATURE_V1_UNAVAILABLE", BACKLANE_FEATURE_V1_UNAVAILABLE},
         {"BACKLANE_FEATURE_V1_AVAILABLE", BACKLANE_FEATURE_V1_AVAILABLE}},
        false);
    AppendEnum(
        output,
        "BacklaneJsonKindV1",
        sizeof(BacklaneJsonKindV1),
        alignof(BacklaneJsonKindV1),
        {{"BACKLANE_JSON_V1_NULL", BACKLANE_JSON_V1_NULL},
         {"BACKLANE_JSON_V1_BOOLEAN", BACKLANE_JSON_V1_BOOLEAN},
         {"BACKLANE_JSON_V1_NUMBER", BACKLANE_JSON_V1_NUMBER},
         {"BACKLANE_JSON_V1_STRING", BACKLANE_JSON_V1_STRING},
         {"BACKLANE_JSON_V1_ARRAY", BACKLANE_JSON_V1_ARRAY},
         {"BACKLANE_JSON_V1_OBJECT", BACKLANE_JSON_V1_OBJECT}},
        false);
    AppendEnum(
        output,
        "BacklaneUe5AhudFrameFlagsV1",
        sizeof(BacklaneUe5AhudFrameFlagsV1),
        alignof(BacklaneUe5AhudFrameFlagsV1),
        {{"BACKLANE_UE5_AHUD_FRAME_V1_NONE", BACKLANE_UE5_AHUD_FRAME_V1_NONE}},
        false);







    AppendEnum(
        output,
        "BacklaneEspBoxFlagsV1",
        sizeof(BacklaneEspBoxFlagsV1),
        alignof(BacklaneEspBoxFlagsV1),
        {{"BACKLANE_ESP_BOX_V1_NONE", BACKLANE_ESP_BOX_V1_NONE},
         {"BACKLANE_ESP_BOX_V1_OUTLINE", BACKLANE_ESP_BOX_V1_OUTLINE}},
        false);







    AppendEnum(
        output,
        "BacklaneNotificationSeverityV1",
        sizeof(BacklaneNotificationSeverityV1),
        alignof(BacklaneNotificationSeverityV1),
        {{"BACKLANE_NOTIFICATION_V1_INFO", BACKLANE_NOTIFICATION_V1_INFO},
         {"BACKLANE_NOTIFICATION_V1_WARNING", BACKLANE_NOTIFICATION_V1_WARNING},
         {"BACKLANE_NOTIFICATION_V1_ERROR", BACKLANE_NOTIFICATION_V1_ERROR}},
        false);
    AppendEnum(
        output,
        "BacklaneSignatureMemberAccessV2",
        sizeof(BacklaneSignatureMemberAccessV2),
        alignof(BacklaneSignatureMemberAccessV2),
        {{"BACKLANE_SIGNATURE_MEMBER_READ_V2", BACKLANE_SIGNATURE_MEMBER_READ_V2},
         {"BACKLANE_SIGNATURE_MEMBER_WRITE_V2", BACKLANE_SIGNATURE_MEMBER_WRITE_V2},
         {"BACKLANE_SIGNATURE_MEMBER_ADDRESS_V2", BACKLANE_SIGNATURE_MEMBER_ADDRESS_V2}},
        false);
    AppendEnum(
        output,
        "BacklaneHookKindV1",
        sizeof(BacklaneHookKindV1),
        alignof(BacklaneHookKindV1),
        {{"BACKLANE_HOOK_V1_FUNCTION", BACKLANE_HOOK_V1_FUNCTION},
         {"BACKLANE_HOOK_V1_IAT", BACKLANE_HOOK_V1_IAT},
         {"BACKLANE_HOOK_V1_EXPORT", BACKLANE_HOOK_V1_EXPORT},
         {"BACKLANE_HOOK_V1_VTABLE", BACKLANE_HOOK_V1_VTABLE}},
        false);
    AppendEnum(
        output,
        "BacklaneUiFrameStateV1",
        sizeof(BacklaneUiFrameStateV1),
        alignof(BacklaneUiFrameStateV1),
        {{"BACKLANE_UI_FRAME_V1_NONE", BACKLANE_UI_FRAME_V1_NONE},
         {"BACKLANE_UI_FRAME_V1_ITEM_HOVERED", BACKLANE_UI_FRAME_V1_ITEM_HOVERED},
         {"BACKLANE_UI_FRAME_V1_WINDOW_FOCUSED", BACKLANE_UI_FRAME_V1_WINDOW_FOCUSED},
         {"BACKLANE_UI_FRAME_V1_ITEM_ACTIVE", BACKLANE_UI_FRAME_V1_ITEM_ACTIVE},
         {"BACKLANE_UI_FRAME_V1_WANT_CAPTURE_MOUSE", BACKLANE_UI_FRAME_V1_WANT_CAPTURE_MOUSE},
         {"BACKLANE_UI_FRAME_V1_WANT_CAPTURE_KEYBOARD",
          BACKLANE_UI_FRAME_V1_WANT_CAPTURE_KEYBOARD},
         {"BACKLANE_UI_FRAME_V1_WANT_TEXT_INPUT", BACKLANE_UI_FRAME_V1_WANT_TEXT_INPUT}},
        false);
    AppendEnum(
        output,
        "BacklaneUiTextInputFlagsV1",
        sizeof(BacklaneUiTextInputFlagsV1),
        alignof(BacklaneUiTextInputFlagsV1),
        {{"BACKLANE_UI_TEXT_INPUT_V1_NONE", BACKLANE_UI_TEXT_INPUT_V1_NONE},
         {"BACKLANE_UI_TEXT_INPUT_V1_DIGITS", BACKLANE_UI_TEXT_INPUT_V1_DIGITS},
         {"BACKLANE_UI_TEXT_INPUT_V1_PASSWORD", BACKLANE_UI_TEXT_INPUT_V1_PASSWORD}},
        false);
    AppendEnum(
        output,
        "BacklaneUiTableFlagsV1",
        sizeof(BacklaneUiTableFlagsV1),
        alignof(BacklaneUiTableFlagsV1),
        {{"BACKLANE_UI_TABLE_V1_NONE", BACKLANE_UI_TABLE_V1_NONE},
         {"BACKLANE_UI_TABLE_V1_SIZING_FIXED_FIT",
          BACKLANE_UI_TABLE_V1_SIZING_FIXED_FIT},
         {"BACKLANE_UI_TABLE_V1_SIZING_STRETCH_PROP",
          BACKLANE_UI_TABLE_V1_SIZING_STRETCH_PROP}},
        false);
    AppendEnum(
        output,
        "BacklaneUiChildFlagsV1",
        sizeof(BacklaneUiChildFlagsV1),
        alignof(BacklaneUiChildFlagsV1),
        {{"BACKLANE_UI_CHILD_V1_NONE", BACKLANE_UI_CHILD_V1_NONE},
         {"BACKLANE_UI_CHILD_V1_AUTO_RESIZE_Y", BACKLANE_UI_CHILD_V1_AUTO_RESIZE_Y}},
        false);
    AppendEnum(
        output,
        "BacklaneUiTabBarFlagsV1",
        sizeof(BacklaneUiTabBarFlagsV1),
        alignof(BacklaneUiTabBarFlagsV1),
        {{"BACKLANE_UI_TAB_BAR_V1_NONE", BACKLANE_UI_TAB_BAR_V1_NONE},
         {"BACKLANE_UI_TAB_BAR_V1_REORDERABLE", BACKLANE_UI_TAB_BAR_V1_REORDERABLE},
         {"BACKLANE_UI_TAB_BAR_V1_AUTO_SELECT_NEW_TABS",
          BACKLANE_UI_TAB_BAR_V1_AUTO_SELECT_NEW_TABS},
         {"BACKLANE_UI_TAB_BAR_V1_NO_TAB_LIST_SCROLLING_BUTTONS",
          BACKLANE_UI_TAB_BAR_V1_NO_TAB_LIST_SCROLLING_BUTTONS},
         {"BACKLANE_UI_TAB_BAR_V1_NO_TOOLTIP", BACKLANE_UI_TAB_BAR_V1_NO_TOOLTIP},
         {"BACKLANE_UI_TAB_BAR_V1_FITTING_POLICY_RESIZE_DOWN",
          BACKLANE_UI_TAB_BAR_V1_FITTING_POLICY_RESIZE_DOWN},
         {"BACKLANE_UI_TAB_BAR_V1_FITTING_POLICY_SCROLL",
          BACKLANE_UI_TAB_BAR_V1_FITTING_POLICY_SCROLL}},
        false);
    AppendEnum(
        output,
        "BacklaneUiTabItemFlagsV1",
        sizeof(BacklaneUiTabItemFlagsV1),
        alignof(BacklaneUiTabItemFlagsV1),
        {{"BACKLANE_UI_TAB_ITEM_V1_NONE", BACKLANE_UI_TAB_ITEM_V1_NONE},
         {"BACKLANE_UI_TAB_ITEM_V1_UNSAVED_DOCUMENT",
          BACKLANE_UI_TAB_ITEM_V1_UNSAVED_DOCUMENT},
         {"BACKLANE_UI_TAB_ITEM_V1_SET_SELECTED", BACKLANE_UI_TAB_ITEM_V1_SET_SELECTED},
         {"BACKLANE_UI_TAB_ITEM_V1_NO_CLOSE_WITH_MIDDLE_MOUSE_BUTTON",
          BACKLANE_UI_TAB_ITEM_V1_NO_CLOSE_WITH_MIDDLE_MOUSE_BUTTON},
         {"BACKLANE_UI_TAB_ITEM_V1_NO_PUSH_ID", BACKLANE_UI_TAB_ITEM_V1_NO_PUSH_ID},
         {"BACKLANE_UI_TAB_ITEM_V1_NO_TOOLTIP", BACKLANE_UI_TAB_ITEM_V1_NO_TOOLTIP}},
        false);
    AppendEnum(
        output,
        "BacklaneUiGlassVariantV1",
        sizeof(BacklaneUiGlassVariantV1),
        alignof(BacklaneUiGlassVariantV1),
        {{"BACKLANE_UI_GLASS_V1_REGULAR", BACKLANE_UI_GLASS_V1_REGULAR},
         {"BACKLANE_UI_GLASS_V1_CLEAR", BACKLANE_UI_GLASS_V1_CLEAR},
         {"BACKLANE_UI_GLASS_V1_MATERIAL", BACKLANE_UI_GLASS_V1_MATERIAL},
         {"BACKLANE_UI_GLASS_V1_THUMB", BACKLANE_UI_GLASS_V1_THUMB}},
        false);
    AppendEnum(
        output,
        "BacklaneUiGlassFlagsV1",
        sizeof(BacklaneUiGlassFlagsV1),
        alignof(BacklaneUiGlassFlagsV1),
        {{"BACKLANE_UI_GLASS_V1_NONE", BACKLANE_UI_GLASS_V1_NONE},
         {"BACKLANE_UI_GLASS_V1_NO_SHADOW", BACKLANE_UI_GLASS_V1_NO_SHADOW},
         {"BACKLANE_UI_GLASS_V1_NO_RIM", BACKLANE_UI_GLASS_V1_NO_RIM}},
        false);
    AppendEnum(
        output,
        "BacklaneWindowFlagsV1",
        sizeof(BacklaneWindowFlagsV1),
        alignof(BacklaneWindowFlagsV1),
        {{"BACKLANE_WINDOW_V1_NONE", BACKLANE_WINDOW_V1_NONE},
         {"BACKLANE_WINDOW_V1_NO_SAVED_SETTINGS", BACKLANE_WINDOW_V1_NO_SAVED_SETTINGS},
         {"BACKLANE_WINDOW_V1_NO_COLLAPSE", BACKLANE_WINDOW_V1_NO_COLLAPSE}},
        false);
    AppendEnum(
        output,
        "BacklaneGlyphRangeV1",
        sizeof(BacklaneGlyphRangeV1),
        alignof(BacklaneGlyphRangeV1),
        {{"BACKLANE_GLYPH_RANGE_V1_DEFAULT", BACKLANE_GLYPH_RANGE_V1_DEFAULT},
         {"BACKLANE_GLYPH_RANGE_V1_LATIN", BACKLANE_GLYPH_RANGE_V1_LATIN},
         {"BACKLANE_GLYPH_RANGE_V1_CYRILLIC", BACKLANE_GLYPH_RANGE_V1_CYRILLIC},
         {"BACKLANE_GLYPH_RANGE_V1_JAPANESE", BACKLANE_GLYPH_RANGE_V1_JAPANESE},
         {"BACKLANE_GLYPH_RANGE_V1_CHINESE_FULL", BACKLANE_GLYPH_RANGE_V1_CHINESE_FULL},
         {"BACKLANE_GLYPH_RANGE_V1_PRIVATE_USE", BACKLANE_GLYPH_RANGE_V1_PRIVATE_USE}},
        false);
    AppendEnum(
        output,
        "BacklaneFontStateFlagsV1",
        sizeof(BacklaneFontStateFlagsV1),
        alignof(BacklaneFontStateFlagsV1),
        {{"BACKLANE_FONT_STATE_V1_NONE", BACKLANE_FONT_STATE_V1_NONE},
         {"BACKLANE_FONT_STATE_V1_QUEUED", BACKLANE_FONT_STATE_V1_QUEUED},
         {"BACKLANE_FONT_STATE_V1_READY", BACKLANE_FONT_STATE_V1_READY},
         {"BACKLANE_FONT_STATE_V1_FAILED", BACKLANE_FONT_STATE_V1_FAILED},
         {"BACKLANE_FONT_STATE_V1_STALE_DEVICE", BACKLANE_FONT_STATE_V1_STALE_DEVICE}},
        false);
    AppendEnum(
        output,
        "BacklaneTextureFormatV1",
        sizeof(BacklaneTextureFormatV1),
        alignof(BacklaneTextureFormatV1),
        {{"BACKLANE_TEXTURE_FORMAT_V1_AUTO", BACKLANE_TEXTURE_FORMAT_V1_AUTO},
         {"BACKLANE_TEXTURE_FORMAT_V1_RGBA8", BACKLANE_TEXTURE_FORMAT_V1_RGBA8}},
        false);
    AppendEnum(
        output,
        "BacklaneGpuTextureFlagsV1",
        sizeof(BacklaneGpuTextureFlagsV1),
        alignof(BacklaneGpuTextureFlagsV1),
        {{"BACKLANE_GPU_TEXTURE_V1_NONE", BACKLANE_GPU_TEXTURE_V1_NONE},
         {"BACKLANE_GPU_TEXTURE_V1_FORCE_OPAQUE", BACKLANE_GPU_TEXTURE_V1_FORCE_OPAQUE}},
        false);
    AppendEnum(
        output,
        "BacklaneTextureStateFlagsV1",
        sizeof(BacklaneTextureStateFlagsV1),
        alignof(BacklaneTextureStateFlagsV1),
        {{"BACKLANE_TEXTURE_STATE_V1_NONE", BACKLANE_TEXTURE_STATE_V1_NONE},
         {"BACKLANE_TEXTURE_STATE_V1_QUEUED", BACKLANE_TEXTURE_STATE_V1_QUEUED},
         {"BACKLANE_TEXTURE_STATE_V1_READY", BACKLANE_TEXTURE_STATE_V1_READY},
         {"BACKLANE_TEXTURE_STATE_V1_FAILED", BACKLANE_TEXTURE_STATE_V1_FAILED},
         {"BACKLANE_TEXTURE_STATE_V1_STALE_DEVICE", BACKLANE_TEXTURE_STATE_V1_STALE_DEVICE}},
        false);
    AppendEnum(
        output,
        "BacklaneInputModifiersV1",
        sizeof(BacklaneInputModifiersV1),
        alignof(BacklaneInputModifiersV1),
        {{"BACKLANE_INPUT_MODIFIER_V1_NONE", BACKLANE_INPUT_MODIFIER_V1_NONE},
         {"BACKLANE_INPUT_MODIFIER_V1_SHIFT", BACKLANE_INPUT_MODIFIER_V1_SHIFT},
         {"BACKLANE_INPUT_MODIFIER_V1_CONTROL", BACKLANE_INPUT_MODIFIER_V1_CONTROL},
         {"BACKLANE_INPUT_MODIFIER_V1_ALT", BACKLANE_INPUT_MODIFIER_V1_ALT},
         {"BACKLANE_INPUT_MODIFIER_V1_SUPER", BACKLANE_INPUT_MODIFIER_V1_SUPER}},
        false);
    AppendEnum(
        output,
        "BacklaneInputCaptureFlagsV1",
        sizeof(BacklaneInputCaptureFlagsV1),
        alignof(BacklaneInputCaptureFlagsV1),
        {{"BACKLANE_INPUT_CAPTURE_V1_NONE", BACKLANE_INPUT_CAPTURE_V1_NONE},
         {"BACKLANE_INPUT_CAPTURE_V1_MOUSE", BACKLANE_INPUT_CAPTURE_V1_MOUSE},
         {"BACKLANE_INPUT_CAPTURE_V1_KEYBOARD", BACKLANE_INPUT_CAPTURE_V1_KEYBOARD},
         {"BACKLANE_INPUT_CAPTURE_V1_TEXT", BACKLANE_INPUT_CAPTURE_V1_TEXT}},
        false);
    AppendEnum(
        output,
        "BacklaneHotkeyFlagsV1",
        sizeof(BacklaneHotkeyFlagsV1),
        alignof(BacklaneHotkeyFlagsV1),
        {{"BACKLANE_HOTKEY_V1_NONE", BACKLANE_HOTKEY_V1_NONE},
         {"BACKLANE_HOTKEY_V1_ALLOW_EXTRA_MODIFIERS",
          BACKLANE_HOTKEY_V1_ALLOW_EXTRA_MODIFIERS},
         {"BACKLANE_HOTKEY_V1_ALLOW_WHILE_UI_CAPTURED",
          BACKLANE_HOTKEY_V1_ALLOW_WHILE_UI_CAPTURED},
         {"BACKLANE_HOTKEY_V1_ONLY_WHILE_UI_CAPTURED",
          BACKLANE_HOTKEY_V1_ONLY_WHILE_UI_CAPTURED}},
        false);
    AppendEnum(
        output,
        "BacklaneCoreLogLevelV1",
        sizeof(BacklaneCoreLogLevelV1),
        alignof(BacklaneCoreLogLevelV1),
        {{"BACKLANE_CORE_LOG_LEVEL_V1_TRACE", BACKLANE_CORE_LOG_LEVEL_V1_TRACE},
         {"BACKLANE_CORE_LOG_LEVEL_V1_INFO", BACKLANE_CORE_LOG_LEVEL_V1_INFO},
         {"BACKLANE_CORE_LOG_LEVEL_V1_WARNING", BACKLANE_CORE_LOG_LEVEL_V1_WARNING},
         {"BACKLANE_CORE_LOG_LEVEL_V1_ERROR", BACKLANE_CORE_LOG_LEVEL_V1_ERROR}},
        false);
    AppendEnum(
        output,
        "BacklaneIpcModeV1",
        sizeof(BacklaneIpcModeV1),
        alignof(BacklaneIpcModeV1),
        {{"BACKLANE_IPC_MODE_V1_SYNC_REQUEST", BACKLANE_IPC_MODE_V1_SYNC_REQUEST},
         {"BACKLANE_IPC_MODE_V1_ASYNC_REQUEST", BACKLANE_IPC_MODE_V1_ASYNC_REQUEST},
         {"BACKLANE_IPC_MODE_V1_EVENT", BACKLANE_IPC_MODE_V1_EVENT}},
        false);
    AppendEnum(
        output,
        "BacklaneIpcAffinityV1",
        sizeof(BacklaneIpcAffinityV1),
        alignof(BacklaneIpcAffinityV1),
        {{"BACKLANE_IPC_AFFINITY_V1_CALLER", BACKLANE_IPC_AFFINITY_V1_CALLER},
         {"BACKLANE_IPC_AFFINITY_V1_WORKER", BACKLANE_IPC_AFFINITY_V1_WORKER},
         {"BACKLANE_IPC_AFFINITY_V1_LIFECYCLE", BACKLANE_IPC_AFFINITY_V1_LIFECYCLE},
         {"BACKLANE_IPC_AFFINITY_V1_GAME", BACKLANE_IPC_AFFINITY_V1_GAME},
         {"BACKLANE_IPC_AFFINITY_V1_RENDER", BACKLANE_IPC_AFFINITY_V1_RENDER}},
        false);
    AppendEnum(
        output,
        "BacklaneIpcReentrancyV1",
        sizeof(BacklaneIpcReentrancyV1),
        alignof(BacklaneIpcReentrancyV1),
        {{"BACKLANE_IPC_REENTRANCY_V1_REJECT", BACKLANE_IPC_REENTRANCY_V1_REJECT},
         {"BACKLANE_IPC_REENTRANCY_V1_ALLOW", BACKLANE_IPC_REENTRANCY_V1_ALLOW}},
        false);
    AppendEnum(
        output,
        "BacklaneIpcErrorV1",
        sizeof(BacklaneIpcErrorV1),
        alignof(BacklaneIpcErrorV1),
        {{"BACKLANE_IPC_ERROR_V1_NONE", BACKLANE_IPC_ERROR_V1_NONE},
         {"BACKLANE_IPC_ERROR_V1_PROVIDER_MISSING", BACKLANE_IPC_ERROR_V1_PROVIDER_MISSING},
         {"BACKLANE_IPC_ERROR_V1_VERSION_MISMATCH", BACKLANE_IPC_ERROR_V1_VERSION_MISMATCH},
         {"BACKLANE_IPC_ERROR_V1_SCHEMA_MISMATCH", BACKLANE_IPC_ERROR_V1_SCHEMA_MISMATCH},
         {"BACKLANE_IPC_ERROR_V1_MODE_UNAVAILABLE", BACKLANE_IPC_ERROR_V1_MODE_UNAVAILABLE},
         {"BACKLANE_IPC_ERROR_V1_TIMEOUT", BACKLANE_IPC_ERROR_V1_TIMEOUT},
         {"BACKLANE_IPC_ERROR_V1_REENTRANT_CYCLE", BACKLANE_IPC_ERROR_V1_REENTRANT_CYCLE},
         {"BACKLANE_IPC_ERROR_V1_QUEUE_FULL", BACKLANE_IPC_ERROR_V1_QUEUE_FULL},
         {"BACKLANE_IPC_ERROR_V1_STALE_GENERATION", BACKLANE_IPC_ERROR_V1_STALE_GENERATION},
         {"BACKLANE_IPC_ERROR_V1_DEPENDENCY_REQUIRED", BACKLANE_IPC_ERROR_V1_DEPENDENCY_REQUIRED}},
        true);
    output.append("  },\n");

    output.append("  \"structs\": {\n");
    AppendStruct(
        output,
        "BacklaneStringViewV1",
        sizeof(BacklaneStringViewV1),
        alignof(BacklaneStringViewV1),
        {{"data", offsetof(BacklaneStringViewV1, data)}, {"size", offsetof(BacklaneStringViewV1, size)}},
        false);
    AppendStruct(
        output,
        "BacklaneByteSpanV1",
        sizeof(BacklaneByteSpanV1),
        alignof(BacklaneByteSpanV1),
        {{"data", offsetof(BacklaneByteSpanV1, data)}, {"size", offsetof(BacklaneByteSpanV1, size)}},
        false);
    AppendStruct(
        output,
        "BacklaneMutableByteSpanV1",
        sizeof(BacklaneMutableByteSpanV1),
        alignof(BacklaneMutableByteSpanV1),
        {{"data", offsetof(BacklaneMutableByteSpanV1, data)},
         {"size", offsetof(BacklaneMutableByteSpanV1, size)}},
        false);
    AppendStruct(
        output,
        "BacklaneStatusV1",
        sizeof(BacklaneStatusV1),
        alignof(BacklaneStatusV1),
        {{"code", offsetof(BacklaneStatusV1, code)},
         {"reserved", offsetof(BacklaneStatusV1, reserved)},
         {"message", offsetof(BacklaneStatusV1, message)}},
        false);
    AppendStruct(
        output,
        "BacklaneAllocatorV1",
        sizeof(BacklaneAllocatorV1),
        alignof(BacklaneAllocatorV1),
        {{"struct_size", offsetof(BacklaneAllocatorV1, struct_size)},
         {"reserved", offsetof(BacklaneAllocatorV1, reserved)},
         {"user", offsetof(BacklaneAllocatorV1, user)},
         {"allocate", offsetof(BacklaneAllocatorV1, allocate)},
         {"reallocate", offsetof(BacklaneAllocatorV1, reallocate)},
         {"release", offsetof(BacklaneAllocatorV1, release)}},
        false);
    AppendStruct(
        output,
        "BacklaneGenerationHandleV1",
        sizeof(BacklaneGenerationHandleV1),
        alignof(BacklaneGenerationHandleV1),
        {{"id", offsetof(BacklaneGenerationHandleV1, id)},
         {"generation", offsetof(BacklaneGenerationHandleV1, generation)}},
        false);
    AppendStruct(
        output,
        "BacklaneHostApiV1",
        sizeof(BacklaneHostApiV1),
        alignof(BacklaneHostApiV1),
        {{"struct_size", offsetof(BacklaneHostApiV1, struct_size)},
         {"api_major", offsetof(BacklaneHostApiV1, api_major)},
         {"api_minor", offsetof(BacklaneHostApiV1, api_minor)},
         {"host_context", offsetof(BacklaneHostApiV1, host_context)},
         {"allocator", offsetof(BacklaneHostApiV1, allocator)},
         {"query_service", offsetof(BacklaneHostApiV1, query_service)}},
        false);
    AppendStruct(
        output,
        "BacklanePluginDescriptorV1",
        sizeof(BacklanePluginDescriptorV1),
        alignof(BacklanePluginDescriptorV1),
        {{"struct_size", offsetof(BacklanePluginDescriptorV1, struct_size)},
         {"api_major", offsetof(BacklanePluginDescriptorV1, api_major)},
         {"api_minor", offsetof(BacklanePluginDescriptorV1, api_minor)},
         {"id", offsetof(BacklanePluginDescriptorV1, id)},
         {"name", offsetof(BacklanePluginDescriptorV1, name)},
         {"author", offsetof(BacklanePluginDescriptorV1, author)},
         {"version", offsetof(BacklanePluginDescriptorV1, version)},
         {"on_load", offsetof(BacklanePluginDescriptorV1, on_load)},
         {"on_start", offsetof(BacklanePluginDescriptorV1, on_start)},
         {"on_stop", offsetof(BacklanePluginDescriptorV1, on_stop)},
         {"on_unload", offsetof(BacklanePluginDescriptorV1, on_unload)},
         {"on_update", offsetof(BacklanePluginDescriptorV1, on_update)},
         {"on_draw", offsetof(BacklanePluginDescriptorV1, on_draw)},
         {"on_overlay", offsetof(BacklanePluginDescriptorV1, on_overlay)}},
        false);
    AppendStruct(
        output,
        "BacklaneCoreServiceV1",
        sizeof(BacklaneCoreServiceV1),
        alignof(BacklaneCoreServiceV1),
        {{"struct_size", offsetof(BacklaneCoreServiceV1, struct_size)},
         {"service_version", offsetof(BacklaneCoreServiceV1, service_version)},
         {"user", offsetof(BacklaneCoreServiceV1, user)},
         {"log", offsetof(BacklaneCoreServiceV1, log)},
         {"read_memory", offsetof(BacklaneCoreServiceV1, read_memory)},
         {"write_memory", offsetof(BacklaneCoreServiceV1, write_memory)},
         {"plugin_directory", offsetof(BacklaneCoreServiceV1, plugin_directory)}},
        false);
    AppendStruct(
        output,
        "BacklanePluginStateServiceV1",
        sizeof(BacklanePluginStateServiceV1),
        alignof(BacklanePluginStateServiceV1),
        {{"struct_size", offsetof(BacklanePluginStateServiceV1, struct_size)},
         {"service_version", offsetof(BacklanePluginStateServiceV1, service_version)},
         {"user", offsetof(BacklanePluginStateServiceV1, user)},
         {"directory", offsetof(BacklanePluginStateServiceV1, directory)}},
        false);
    AppendStruct(
        output,
        "BacklaneRuntimeInfoV1",
        sizeof(BacklaneRuntimeInfoV1),
        alignof(BacklaneRuntimeInfoV1),
        {{"struct_size", offsetof(BacklaneRuntimeInfoV1, struct_size)},
         {"runtime_version_major", offsetof(BacklaneRuntimeInfoV1, runtime_version_major)},
         {"runtime_version_minor", offsetof(BacklaneRuntimeInfoV1, runtime_version_minor)},
         {"runtime_version_patch", offsetof(BacklaneRuntimeInfoV1, runtime_version_patch)},
         {"process_id", offsetof(BacklaneRuntimeInfoV1, process_id)},
         {"thread_id", offsetof(BacklaneRuntimeInfoV1, thread_id)},
         {"uptime_milliseconds", offsetof(BacklaneRuntimeInfoV1, uptime_milliseconds)},
         {"plugin_generation", offsetof(BacklaneRuntimeInfoV1, plugin_generation)}},
        false);
    AppendStruct(
        output,
        "BacklaneConfigServiceV1",
        sizeof(BacklaneConfigServiceV1),
        alignof(BacklaneConfigServiceV1),
        {{"struct_size", offsetof(BacklaneConfigServiceV1, struct_size)},
         {"service_version", offsetof(BacklaneConfigServiceV1, service_version)},
         {"user", offsetof(BacklaneConfigServiceV1, user)},
         {"register_schema", offsetof(BacklaneConfigServiceV1, register_schema)},
         {"unregister_schema", offsetof(BacklaneConfigServiceV1, unregister_schema)},
         {"read", offsetof(BacklaneConfigServiceV1, read)},
         {"write_atomic", offsetof(BacklaneConfigServiceV1, write_atomic)},
         {"migrate", offsetof(BacklaneConfigServiceV1, migrate)}},
        false);
    AppendStruct(
        output,
        "BacklaneStorageServiceV1",
        sizeof(BacklaneStorageServiceV1),
        alignof(BacklaneStorageServiceV1),
        {{"struct_size", offsetof(BacklaneStorageServiceV1, struct_size)},
         {"service_version", offsetof(BacklaneStorageServiceV1, service_version)},
         {"user", offsetof(BacklaneStorageServiceV1, user)},
         {"read", offsetof(BacklaneStorageServiceV1, read)},
         {"write_atomic", offsetof(BacklaneStorageServiceV1, write_atomic)},
         {"remove", offsetof(BacklaneStorageServiceV1, remove)}},
        false);

    AppendStruct(
        output,
        "BacklaneJsonServiceV1",
        sizeof(BacklaneJsonServiceV1),
        alignof(BacklaneJsonServiceV1),
        {{"struct_size", offsetof(BacklaneJsonServiceV1, struct_size)},
         {"service_version", offsetof(BacklaneJsonServiceV1, service_version)},
         {"user", offsetof(BacklaneJsonServiceV1, user)},
         {"parse", offsetof(BacklaneJsonServiceV1, parse)},
         {"release", offsetof(BacklaneJsonServiceV1, release)},
         {"kind", offsetof(BacklaneJsonServiceV1, kind)},
         {"boolean_value", offsetof(BacklaneJsonServiceV1, boolean_value)},
         {"number_value", offsetof(BacklaneJsonServiceV1, number_value)},
         {"string_value", offsetof(BacklaneJsonServiceV1, string_value)},
         {"array_size", offsetof(BacklaneJsonServiceV1, array_size)},
         {"array_item", offsetof(BacklaneJsonServiceV1, array_item)},
         {"object_size", offsetof(BacklaneJsonServiceV1, object_size)},
         {"object_key_at", offsetof(BacklaneJsonServiceV1, object_key_at)},
         {"object_find", offsetof(BacklaneJsonServiceV1, object_find)},
         {"serialize", offsetof(BacklaneJsonServiceV1, serialize)}},
        false);
    AppendStruct(
        output,
        "BacklaneProfileServiceV1",
        sizeof(BacklaneProfileServiceV1),
        alignof(BacklaneProfileServiceV1),
        {{"struct_size", offsetof(BacklaneProfileServiceV1, struct_size)},
         {"service_version", offsetof(BacklaneProfileServiceV1, service_version)},
         {"user", offsetof(BacklaneProfileServiceV1, user)},
         {"load", offsetof(BacklaneProfileServiceV1, load)}},
        false);
    AppendStruct(
        output,
        "BacklaneRuntimeInfoServiceV1",
        sizeof(BacklaneRuntimeInfoServiceV1),
        alignof(BacklaneRuntimeInfoServiceV1),
        {{"struct_size", offsetof(BacklaneRuntimeInfoServiceV1, struct_size)},
         {"service_version", offsetof(BacklaneRuntimeInfoServiceV1, service_version)},
         {"user", offsetof(BacklaneRuntimeInfoServiceV1, user)},
         {"snapshot", offsetof(BacklaneRuntimeInfoServiceV1, snapshot)},
         {"runtime_version_utf8", offsetof(BacklaneRuntimeInfoServiceV1, runtime_version_utf8)}},
        false);
    AppendStruct(
        output,
        "BacklaneDiagnosticsServiceV1",
        sizeof(BacklaneDiagnosticsServiceV1),
        alignof(BacklaneDiagnosticsServiceV1),
        {{"struct_size", offsetof(BacklaneDiagnosticsServiceV1, struct_size)},
         {"service_version", offsetof(BacklaneDiagnosticsServiceV1, service_version)},
         {"user", offsetof(BacklaneDiagnosticsServiceV1, user)},
         {"register_self_test", offsetof(BacklaneDiagnosticsServiceV1, register_self_test)},
         {"unregister_self_test", offsetof(BacklaneDiagnosticsServiceV1, unregister_self_test)},
         {"run_self_test", offsetof(BacklaneDiagnosticsServiceV1, run_self_test)},
         {"snapshot_json", offsetof(BacklaneDiagnosticsServiceV1, snapshot_json)}},
        false);
    AppendStruct(
        output,
        "BacklaneGameLifecycleServiceV1",
        sizeof(BacklaneGameLifecycleServiceV1),
        alignof(BacklaneGameLifecycleServiceV1),
        {{"struct_size", offsetof(BacklaneGameLifecycleServiceV1, struct_size)},
         {"service_version", offsetof(BacklaneGameLifecycleServiceV1, service_version)},
         {"user", offsetof(BacklaneGameLifecycleServiceV1, user)},
         {"register_stop_cleanup", offsetof(BacklaneGameLifecycleServiceV1, register_stop_cleanup)},
         {"unregister_stop_cleanup", offsetof(BacklaneGameLifecycleServiceV1, unregister_stop_cleanup)}},
        false);
    AppendStruct(
        output,
        "BacklaneSchedulerServiceV1",
        sizeof(BacklaneSchedulerServiceV1),
        alignof(BacklaneSchedulerServiceV1),
        {{"struct_size", offsetof(BacklaneSchedulerServiceV1, struct_size)},
         {"service_version", offsetof(BacklaneSchedulerServiceV1, service_version)},
         {"user", offsetof(BacklaneSchedulerServiceV1, user)},
         {"schedule", offsetof(BacklaneSchedulerServiceV1, schedule)},
         {"cancel", offsetof(BacklaneSchedulerServiceV1, cancel)}},
        false);
    AppendStruct(
        output,
        "BacklaneWebSocketServerInfoV1",
        sizeof(BacklaneWebSocketServerInfoV1),
        alignof(BacklaneWebSocketServerInfoV1),
        {{"struct_size", offsetof(BacklaneWebSocketServerInfoV1, struct_size)},
         {"port", offsetof(BacklaneWebSocketServerInfoV1, port)},
         {"reserved", offsetof(BacklaneWebSocketServerInfoV1, reserved)},
         {"connected_clients", offsetof(BacklaneWebSocketServerInfoV1, connected_clients)},
         {"published_messages", offsetof(BacklaneWebSocketServerInfoV1, published_messages)},
         {"dropped_messages", offsetof(BacklaneWebSocketServerInfoV1, dropped_messages)}},
        false);
    AppendStruct(
        output,
        "BacklaneWebSocketServiceV1",
        sizeof(BacklaneWebSocketServiceV1),
        alignof(BacklaneWebSocketServiceV1),
        {{"struct_size", offsetof(BacklaneWebSocketServiceV1, struct_size)},
         {"service_version", offsetof(BacklaneWebSocketServiceV1, service_version)},
         {"user", offsetof(BacklaneWebSocketServiceV1, user)},
         {"publish_text", offsetof(BacklaneWebSocketServiceV1, publish_text)},
         {"server_info", offsetof(BacklaneWebSocketServiceV1, server_info)},
         {"set_port", offsetof(BacklaneWebSocketServiceV1, set_port)}},
        false);
    AppendStruct(
        output,
        "BacklaneWebRequestV1",
        sizeof(BacklaneWebRequestV1), alignof(BacklaneWebRequestV1),
        {{"struct_size", offsetof(BacklaneWebRequestV1, struct_size)},
         {"reserved", offsetof(BacklaneWebRequestV1, reserved)},
         {"method", offsetof(BacklaneWebRequestV1, method)},
         {"path", offsetof(BacklaneWebRequestV1, path)},
         {"body", offsetof(BacklaneWebRequestV1, body)}}, false);
    AppendStruct(
        output, "BacklaneWebResponseV1",
        sizeof(BacklaneWebResponseV1), alignof(BacklaneWebResponseV1),
        {{"struct_size", offsetof(BacklaneWebResponseV1, struct_size)},
         {"http_status", offsetof(BacklaneWebResponseV1, http_status)},
         {"content_type", offsetof(BacklaneWebResponseV1, content_type)},
         {"reserved", offsetof(BacklaneWebResponseV1, reserved)},
         {"body", offsetof(BacklaneWebResponseV1, body)},
         {"body_size", offsetof(BacklaneWebResponseV1, body_size)}}, false);
    AppendStruct(
        output, "BacklaneWebServiceV1",
        sizeof(BacklaneWebServiceV1), alignof(BacklaneWebServiceV1),
        {{"struct_size", offsetof(BacklaneWebServiceV1, struct_size)},
         {"service_version", offsetof(BacklaneWebServiceV1, service_version)},
         {"user", offsetof(BacklaneWebServiceV1, user)},
         {"register_application", offsetof(BacklaneWebServiceV1, register_application)},
         {"unregister_application", offsetof(BacklaneWebServiceV1, unregister_application)},
         {"application_url", offsetof(BacklaneWebServiceV1, application_url)}}, false);
    AppendStruct(
        output,
        "BacklaneIpcSchemaHashV1",
        sizeof(BacklaneIpcSchemaHashV1),
        alignof(BacklaneIpcSchemaHashV1),
        {{"bytes", offsetof(BacklaneIpcSchemaHashV1, bytes)}},
        false);
    AppendStruct(
        output,
        "BacklaneIpcEndpointDescriptorV1",
        sizeof(BacklaneIpcEndpointDescriptorV1),
        alignof(BacklaneIpcEndpointDescriptorV1),
        {{"struct_size", offsetof(BacklaneIpcEndpointDescriptorV1, struct_size)},
         {"endpoint_id", offsetof(BacklaneIpcEndpointDescriptorV1, endpoint_id)},
         {"major_version", offsetof(BacklaneIpcEndpointDescriptorV1, major_version)},
         {"minor_version", offsetof(BacklaneIpcEndpointDescriptorV1, minor_version)},
         {"request_schema", offsetof(BacklaneIpcEndpointDescriptorV1, request_schema)},
         {"response_schema", offsetof(BacklaneIpcEndpointDescriptorV1, response_schema)},
         {"event_schema", offsetof(BacklaneIpcEndpointDescriptorV1, event_schema)},
         {"modes", offsetof(BacklaneIpcEndpointDescriptorV1, modes)},
         {"affinity", offsetof(BacklaneIpcEndpointDescriptorV1, affinity)},
         {"timeout_milliseconds",
          offsetof(BacklaneIpcEndpointDescriptorV1, timeout_milliseconds)},
         {"reentrancy", offsetof(BacklaneIpcEndpointDescriptorV1, reentrancy)},
         {"maximum_request_bytes",
          offsetof(BacklaneIpcEndpointDescriptorV1, maximum_request_bytes)},
         {"maximum_response_bytes",
          offsetof(BacklaneIpcEndpointDescriptorV1, maximum_response_bytes)},
         {"maximum_event_bytes",
          offsetof(BacklaneIpcEndpointDescriptorV1, maximum_event_bytes)},
         {"maximum_queue_depth",
          offsetof(BacklaneIpcEndpointDescriptorV1, maximum_queue_depth)}},
        false);
    AppendStruct(
        output,
        "BacklaneIpcEndpointSelectorV1",
        sizeof(BacklaneIpcEndpointSelectorV1),
        alignof(BacklaneIpcEndpointSelectorV1),
        {{"struct_size", offsetof(BacklaneIpcEndpointSelectorV1, struct_size)},
         {"endpoint_id", offsetof(BacklaneIpcEndpointSelectorV1, endpoint_id)},
         {"major_version", offsetof(BacklaneIpcEndpointSelectorV1, major_version)},
         {"minimum_minor_version",
          offsetof(BacklaneIpcEndpointSelectorV1, minimum_minor_version)},
         {"request_schema", offsetof(BacklaneIpcEndpointSelectorV1, request_schema)},
         {"response_schema", offsetof(BacklaneIpcEndpointSelectorV1, response_schema)},
         {"event_schema", offsetof(BacklaneIpcEndpointSelectorV1, event_schema)}},
        false);
    AppendStruct(
        output,
        "BacklaneIpcRequestContextV1",
        sizeof(BacklaneIpcRequestContextV1),
        alignof(BacklaneIpcRequestContextV1),
        {{"struct_size", offsetof(BacklaneIpcRequestContextV1, struct_size)},
         {"reserved", offsetof(BacklaneIpcRequestContextV1, reserved)},
         {"request_id", offsetof(BacklaneIpcRequestContextV1, request_id)},
         {"caller_plugin_id", offsetof(BacklaneIpcRequestContextV1, caller_plugin_id)}},
        false);
    AppendStruct(
        output,
        "BacklaneIpcServiceV1",
        sizeof(BacklaneIpcServiceV1),
        alignof(BacklaneIpcServiceV1),
        {{"struct_size", offsetof(BacklaneIpcServiceV1, struct_size)},
         {"service_version", offsetof(BacklaneIpcServiceV1, service_version)},
         {"user", offsetof(BacklaneIpcServiceV1, user)},
         {"register_endpoint", offsetof(BacklaneIpcServiceV1, register_endpoint)},
         {"unregister_endpoint", offsetof(BacklaneIpcServiceV1, unregister_endpoint)},
         {"invoke", offsetof(BacklaneIpcServiceV1, invoke)},
         {"invoke_async", offsetof(BacklaneIpcServiceV1, invoke_async)},
         {"cancel", offsetof(BacklaneIpcServiceV1, cancel)},
         {"subscribe", offsetof(BacklaneIpcServiceV1, subscribe)},
         {"unsubscribe", offsetof(BacklaneIpcServiceV1, unsubscribe)},
         {"publish", offsetof(BacklaneIpcServiceV1, publish)}},
        false);
    AppendStruct(
        output,
        "BacklaneCommandsServiceV1",
        sizeof(BacklaneCommandsServiceV1),
        alignof(BacklaneCommandsServiceV1),
        {{"struct_size", offsetof(BacklaneCommandsServiceV1, struct_size)},
         {"service_version", offsetof(BacklaneCommandsServiceV1, service_version)},
         {"user", offsetof(BacklaneCommandsServiceV1, user)},
         {"register_command", offsetof(BacklaneCommandsServiceV1, register_command)},
         {"unregister_command", offsetof(BacklaneCommandsServiceV1, unregister_command)},
         {"invoke", offsetof(BacklaneCommandsServiceV1, invoke)}},
        false);
    AppendStruct(
        output,
        "BacklaneNotificationsServiceV1",
        sizeof(BacklaneNotificationsServiceV1),
        alignof(BacklaneNotificationsServiceV1),
        {{"struct_size", offsetof(BacklaneNotificationsServiceV1, struct_size)},
         {"service_version", offsetof(BacklaneNotificationsServiceV1, service_version)},
         {"user", offsetof(BacklaneNotificationsServiceV1, user)},
         {"post", offsetof(BacklaneNotificationsServiceV1, post)},
         {"dismiss", offsetof(BacklaneNotificationsServiceV1, dismiss)}},
        false);
    AppendStruct(
        output,
        "BacklaneHookRequestV1",
        sizeof(BacklaneHookRequestV1),
        alignof(BacklaneHookRequestV1),
        {{"struct_size", offsetof(BacklaneHookRequestV1, struct_size)},
         {"kind", offsetof(BacklaneHookRequestV1, kind)},
         {"target", offsetof(BacklaneHookRequestV1, target)},
         {"detour", offsetof(BacklaneHookRequestV1, detour)},
         {"label", offsetof(BacklaneHookRequestV1, label)}},
        false);
    AppendStruct(
        output,
        "BacklaneSignatureServiceV1",
        sizeof(BacklaneSignatureServiceV1),
        alignof(BacklaneSignatureServiceV1),
        {{"struct_size", offsetof(BacklaneSignatureServiceV1, struct_size)},
         {"service_version", offsetof(BacklaneSignatureServiceV1, service_version)},
         {"user", offsetof(BacklaneSignatureServiceV1, user)},
         {"resolve", offsetof(BacklaneSignatureServiceV1, resolve)}},
        false);
    AppendStruct(
        output,
        "BacklaneSignatureFieldV2",
        sizeof(BacklaneSignatureFieldV2),
        alignof(BacklaneSignatureFieldV2),
        {{"struct_size", offsetof(BacklaneSignatureFieldV2, struct_size)},
         {"id", offsetof(BacklaneSignatureFieldV2, id)},
         {"seed_offset", offsetof(BacklaneSignatureFieldV2, seed_offset)},
         {"alignment", offsetof(BacklaneSignatureFieldV2, alignment)}},
        false);
    AppendStruct(
        output,
        "BacklaneSignatureMemberV2",
        sizeof(BacklaneSignatureMemberV2),
        alignof(BacklaneSignatureMemberV2),
        {{"struct_size", offsetof(BacklaneSignatureMemberV2, struct_size)},
         {"field_index", offsetof(BacklaneSignatureMemberV2, field_index)},
         {"addend", offsetof(BacklaneSignatureMemberV2, addend)},
         {"width", offsetof(BacklaneSignatureMemberV2, width)},
         {"access", offsetof(BacklaneSignatureMemberV2, access)}},
        false);
    AppendStruct(
        output,
        "BacklaneSignatureWitnessV2",
        sizeof(BacklaneSignatureWitnessV2),
        alignof(BacklaneSignatureWitnessV2),
        {{"struct_size", offsetof(BacklaneSignatureWitnessV2, struct_size)},
         {"id", offsetof(BacklaneSignatureWitnessV2, id)},
         {"pattern", offsetof(BacklaneSignatureWitnessV2, pattern)},
         {"members", offsetof(BacklaneSignatureWitnessV2, members)},
         {"member_count", offsetof(BacklaneSignatureWitnessV2, member_count)}},
        false);
    AppendStruct(
        output,
        "BacklaneSignatureLayoutRequestV2",
        sizeof(BacklaneSignatureLayoutRequestV2),
        alignof(BacklaneSignatureLayoutRequestV2),
        {{"struct_size", offsetof(BacklaneSignatureLayoutRequestV2, struct_size)},
         {"module_name", offsetof(BacklaneSignatureLayoutRequestV2, module_name)},
         {"section_name", offsetof(BacklaneSignatureLayoutRequestV2, section_name)},
         {"fields", offsetof(BacklaneSignatureLayoutRequestV2, fields)},
         {"field_count", offsetof(BacklaneSignatureLayoutRequestV2, field_count)},
         {"witnesses", offsetof(BacklaneSignatureLayoutRequestV2, witnesses)},
         {"witness_count", offsetof(BacklaneSignatureLayoutRequestV2, witness_count)}},
        false);
    AppendStruct(
        output,
        "BacklaneSignatureServiceV2",
        sizeof(BacklaneSignatureServiceV2),
        alignof(BacklaneSignatureServiceV2),
        {{"struct_size", offsetof(BacklaneSignatureServiceV2, struct_size)},
         {"service_version", offsetof(BacklaneSignatureServiceV2, service_version)},
         {"user", offsetof(BacklaneSignatureServiceV2, user)},
         {"resolve", offsetof(BacklaneSignatureServiceV2, resolve)},
         {"resolve_layout", offsetof(BacklaneSignatureServiceV2, resolve_layout)}},
        false);
    AppendStruct(
        output,
        "BacklaneSignatureServiceV3",
        sizeof(BacklaneSignatureServiceV3),
        alignof(BacklaneSignatureServiceV3),
        {{"struct_size", offsetof(BacklaneSignatureServiceV3, struct_size)},
         {"service_version", offsetof(BacklaneSignatureServiceV3, service_version)},
         {"user", offsetof(BacklaneSignatureServiceV3, user)},
         {"resolve", offsetof(BacklaneSignatureServiceV3, resolve)},
         {"resolve_layout", offsetof(BacklaneSignatureServiceV3, resolve_layout)},
         {"resolve_batch", offsetof(BacklaneSignatureServiceV3, resolve_batch)}},
        false);
    AppendStruct(
        output,
        "BacklaneHookServiceV1",
        sizeof(BacklaneHookServiceV1),
        alignof(BacklaneHookServiceV1),
        {{"struct_size", offsetof(BacklaneHookServiceV1, struct_size)},
         {"service_version", offsetof(BacklaneHookServiceV1, service_version)},
         {"user", offsetof(BacklaneHookServiceV1, user)},
         {"create", offsetof(BacklaneHookServiceV1, create)},
         {"release", offsetof(BacklaneHookServiceV1, release)},
         {"begin_callback", offsetof(BacklaneHookServiceV1, begin_callback)},
         {"end_callback", offsetof(BacklaneHookServiceV1, end_callback)}},
        false);
    AppendStruct(
        output,
        "BacklanePatchServiceV1",
        sizeof(BacklanePatchServiceV1),
        alignof(BacklanePatchServiceV1),
        {{"struct_size", offsetof(BacklanePatchServiceV1, struct_size)},
         {"service_version", offsetof(BacklanePatchServiceV1, service_version)},
         {"user", offsetof(BacklanePatchServiceV1, user)},
         {"apply", offsetof(BacklanePatchServiceV1, apply)},
         {"release", offsetof(BacklanePatchServiceV1, release)}},
        false);
    AppendStruct(
        output,
        "BacklaneEspCameraV1",
        sizeof(BacklaneEspCameraV1),
        alignof(BacklaneEspCameraV1),
        {{"struct_size", offsetof(BacklaneEspCameraV1, struct_size)},
         {"flags", offsetof(BacklaneEspCameraV1, flags)},
         {"position", offsetof(BacklaneEspCameraV1, position)},
         {"rotation", offsetof(BacklaneEspCameraV1, rotation)},
         {"horizontal_fov_degrees", offsetof(BacklaneEspCameraV1, horizontal_fov_degrees)},
         {"reserved", offsetof(BacklaneEspCameraV1, reserved)}},
        false);
    AppendStruct(
        output,
        "BacklaneEspEntityBoundsV1",
        sizeof(BacklaneEspEntityBoundsV1),
        alignof(BacklaneEspEntityBoundsV1),
        {{"struct_size", offsetof(BacklaneEspEntityBoundsV1, struct_size)},
         {"flags", offsetof(BacklaneEspEntityBoundsV1, flags)},
         {"center", offsetof(BacklaneEspEntityBoundsV1, center)},
         {"extent", offsetof(BacklaneEspEntityBoundsV1, extent)}},
        false);
    AppendStruct(
        output,
        "BacklaneEspBoxStyleV1",
        sizeof(BacklaneEspBoxStyleV1),
        alignof(BacklaneEspBoxStyleV1),
        {{"struct_size", offsetof(BacklaneEspBoxStyleV1, struct_size)},
         {"flags", offsetof(BacklaneEspBoxStyleV1, flags)},
         {"color_rgba", offsetof(BacklaneEspBoxStyleV1, color_rgba)},
         {"outline_color_rgba", offsetof(BacklaneEspBoxStyleV1, outline_color_rgba)},
         {"thickness", offsetof(BacklaneEspBoxStyleV1, thickness)},
         {"outline_thickness", offsetof(BacklaneEspBoxStyleV1, outline_thickness)}},
        false);
    AppendStruct(
        output,
        "BacklaneUiGlassStyleV1",
        sizeof(BacklaneUiGlassStyleV1),
        alignof(BacklaneUiGlassStyleV1),
        {{"struct_size", offsetof(BacklaneUiGlassStyleV1, struct_size)},
         {"flags", offsetof(BacklaneUiGlassStyleV1, flags)},
         {"variant", offsetof(BacklaneUiGlassStyleV1, variant)},
         {"tint_rgba", offsetof(BacklaneUiGlassStyleV1, tint_rgba)},
         {"rounding", offsetof(BacklaneUiGlassStyleV1, rounding)},
         {"scale", offsetof(BacklaneUiGlassStyleV1, scale)},
         {"opacity", offsetof(BacklaneUiGlassStyleV1, opacity)},
         {"refraction_scale", offsetof(BacklaneUiGlassStyleV1, refraction_scale)}},
        false);
    AppendStruct(
        output,
        "BacklaneUiLayoutMetricsV1",
        sizeof(BacklaneUiLayoutMetricsV1),
        alignof(BacklaneUiLayoutMetricsV1),
        {{"struct_size", offsetof(BacklaneUiLayoutMetricsV1, struct_size)},
         {"reserved", offsetof(BacklaneUiLayoutMetricsV1, reserved)},
         {"available_width", offsetof(BacklaneUiLayoutMetricsV1, available_width)},
         {"available_height", offsetof(BacklaneUiLayoutMetricsV1, available_height)},
         {"cursor_x", offsetof(BacklaneUiLayoutMetricsV1, cursor_x)},
         {"font_size", offsetof(BacklaneUiLayoutMetricsV1, font_size)},
         {"frame_height", offsetof(BacklaneUiLayoutMetricsV1, frame_height)},
         {"item_spacing_x", offsetof(BacklaneUiLayoutMetricsV1, item_spacing_x)},
         {"item_spacing_y", offsetof(BacklaneUiLayoutMetricsV1, item_spacing_y)},
         {"frame_padding_x", offsetof(BacklaneUiLayoutMetricsV1, frame_padding_x)},
         {"cell_padding_x", offsetof(BacklaneUiLayoutMetricsV1, cell_padding_x)},
         {"cell_padding_y", offsetof(BacklaneUiLayoutMetricsV1, cell_padding_y)},
         {"tab_bar_trailing_height", offsetof(BacklaneUiLayoutMetricsV1, tab_bar_trailing_height)}},
        false);
    AppendStruct(
        output,
        "BacklaneUiServiceV1",
        sizeof(BacklaneUiServiceV1),
        alignof(BacklaneUiServiceV1),
        {{"struct_size", offsetof(BacklaneUiServiceV1, struct_size)},
         {"service_version", offsetof(BacklaneUiServiceV1, service_version)},
         {"user", offsetof(BacklaneUiServiceV1, user)},
         {"set_next_window_size", offsetof(BacklaneUiServiceV1, set_next_window_size)},
         {"begin_window", offsetof(BacklaneUiServiceV1, begin_window)},
         {"end_window", offsetof(BacklaneUiServiceV1, end_window)},
         {"text", offsetof(BacklaneUiServiceV1, text)},
         {"button", offsetof(BacklaneUiServiceV1, button)},
         {"draw_entity_bbox", offsetof(BacklaneUiServiceV1, draw_entity_bbox)},
         {"checkbox", offsetof(BacklaneUiServiceV1, checkbox)},
         {"slider_float", offsetof(BacklaneUiServiceV1, slider_float)},
         {"color_edit4", offsetof(BacklaneUiServiceV1, color_edit4)},
         {"draw_entity_box3d", offsetof(BacklaneUiServiceV1, draw_entity_box3d)},
         {"draw_entity_label", offsetof(BacklaneUiServiceV1, draw_entity_label)},
         {"separator", offsetof(BacklaneUiServiceV1, separator)},
         {"begin_child", offsetof(BacklaneUiServiceV1, begin_child)},
         {"end_child", offsetof(BacklaneUiServiceV1, end_child)},
         {"begin_table", offsetof(BacklaneUiServiceV1, begin_table)},
         {"table_next_row", offsetof(BacklaneUiServiceV1, table_next_row)},
         {"table_next_column", offsetof(BacklaneUiServiceV1, table_next_column)},
         {"end_table", offsetof(BacklaneUiServiceV1, end_table)},
         {"begin_menu", offsetof(BacklaneUiServiceV1, begin_menu)},
         {"end_menu", offsetof(BacklaneUiServiceV1, end_menu)},
         {"open_popup", offsetof(BacklaneUiServiceV1, open_popup)},
         {"begin_popup_modal", offsetof(BacklaneUiServiceV1, begin_popup_modal)},
         {"end_popup", offsetof(BacklaneUiServiceV1, end_popup)},
         {"close_current_popup", offsetof(BacklaneUiServiceV1, close_current_popup)},
         {"filter_match", offsetof(BacklaneUiServiceV1, filter_match)},
         {"frame_state", offsetof(BacklaneUiServiceV1, frame_state)},
         {"set_next_window_size_constraints",
          offsetof(BacklaneUiServiceV1, set_next_window_size_constraints)},
         {"get_window_size", offsetof(BacklaneUiServiceV1, get_window_size)},
         {"input_uint32", offsetof(BacklaneUiServiceV1, input_uint32)},
         {"input_double", offsetof(BacklaneUiServiceV1, input_double)},
         {"developer_mode_enabled", offsetof(BacklaneUiServiceV1, developer_mode_enabled)},
         {"input_text", offsetof(BacklaneUiServiceV1, input_text)},
         {"button_enabled", offsetof(BacklaneUiServiceV1, button_enabled)},
         {"same_line", offsetof(BacklaneUiServiceV1, same_line)},
         {"set_cursor_pos_x", offsetof(BacklaneUiServiceV1, set_cursor_pos_x)},
         {"text_link", offsetof(BacklaneUiServiceV1, text_link)},
         {"begin_tab_bar", offsetof(BacklaneUiServiceV1, begin_tab_bar)},
         {"begin_tab_item", offsetof(BacklaneUiServiceV1, begin_tab_item)},
         {"end_tab_item", offsetof(BacklaneUiServiceV1, end_tab_item)},
         {"end_tab_bar", offsetof(BacklaneUiServiceV1, end_tab_bar)},
         {"text_wrapped", offsetof(BacklaneUiServiceV1, text_wrapped)},
         {"begin_child_auto_fit_y", offsetof(BacklaneUiServiceV1, begin_child_auto_fit_y)},
         {"slider_float_enabled", offsetof(BacklaneUiServiceV1, slider_float_enabled)},
         {"set_next_item_width", offsetof(BacklaneUiServiceV1, set_next_item_width)},
         {"overlay_viewport_size", offsetof(BacklaneUiServiceV1, overlay_viewport_size)},
         {"overlay_glass", offsetof(BacklaneUiServiceV1, overlay_glass)},
         {"overlay_rect_filled", offsetof(BacklaneUiServiceV1, overlay_rect_filled)},
         {"overlay_line", offsetof(BacklaneUiServiceV1, overlay_line)},
         {"overlay_circle", offsetof(BacklaneUiServiceV1, overlay_circle)},
         {"overlay_ring_sector", offsetof(BacklaneUiServiceV1, overlay_ring_sector)},
         {"overlay_measure_text", offsetof(BacklaneUiServiceV1, overlay_measure_text)},
         {"overlay_text", offsetof(BacklaneUiServiceV1, overlay_text)},
         {"overlay_glass_ring_sector", offsetof(BacklaneUiServiceV1, overlay_glass_ring_sector)},
         {"draw_screen_primitives", offsetof(BacklaneUiServiceV1, draw_screen_primitives)},
         {"checkbox_square", offsetof(BacklaneUiServiceV1, checkbox_square)},
         {"button_selected", offsetof(BacklaneUiServiceV1, button_selected)},
         {"get_layout_metrics", offsetof(BacklaneUiServiceV1, get_layout_metrics)},
         {"draw_screen_text", offsetof(BacklaneUiServiceV1, draw_screen_text)}},
        false);
    AppendStruct(
        output,
        "BacklaneWindowSpecV1",
        sizeof(BacklaneWindowSpecV1),
        alignof(BacklaneWindowSpecV1),
        {{"struct_size", offsetof(BacklaneWindowSpecV1, struct_size)},
         {"flags", offsetof(BacklaneWindowSpecV1, flags)},
         {"id", offsetof(BacklaneWindowSpecV1, id)},
         {"title", offsetof(BacklaneWindowSpecV1, title)},
         {"initial_width", offsetof(BacklaneWindowSpecV1, initial_width)},
         {"initial_height", offsetof(BacklaneWindowSpecV1, initial_height)},
         {"minimum_width", offsetof(BacklaneWindowSpecV1, minimum_width)},
         {"minimum_height", offsetof(BacklaneWindowSpecV1, minimum_height)},
         {"maximum_width", offsetof(BacklaneWindowSpecV1, maximum_width)},
         {"maximum_height", offsetof(BacklaneWindowSpecV1, maximum_height)},
         {"default_open", offsetof(BacklaneWindowSpecV1, default_open)},
         {"reserved", offsetof(BacklaneWindowSpecV1, reserved)}},
        false);
    AppendStruct(
        output,
        "BacklaneWindowStateV1",
        sizeof(BacklaneWindowStateV1),
        alignof(BacklaneWindowStateV1),
        {{"struct_size", offsetof(BacklaneWindowStateV1, struct_size)},
         {"flags", offsetof(BacklaneWindowStateV1, flags)},
         {"width", offsetof(BacklaneWindowStateV1, width)},
         {"height", offsetof(BacklaneWindowStateV1, height)},
         {"ui_generation", offsetof(BacklaneWindowStateV1, ui_generation)},
         {"open", offsetof(BacklaneWindowStateV1, open)},
         {"reserved", offsetof(BacklaneWindowStateV1, reserved)}},
        false);
    AppendStruct(
        output,
        "BacklaneFontRequestV1",
        sizeof(BacklaneFontRequestV1),
        alignof(BacklaneFontRequestV1),
        {{"struct_size", offsetof(BacklaneFontRequestV1, struct_size)},
         {"flags", offsetof(BacklaneFontRequestV1, flags)},
         {"relative_path", offsetof(BacklaneFontRequestV1, relative_path)},
         {"size_pixels", offsetof(BacklaneFontRequestV1, size_pixels)},
         {"glyph_range", offsetof(BacklaneFontRequestV1, glyph_range)},
         {"reserved", offsetof(BacklaneFontRequestV1, reserved)}},
        false);
    AppendStruct(
        output,
        "BacklaneFontStateV1",
        sizeof(BacklaneFontStateV1),
        alignof(BacklaneFontStateV1),
        {{"struct_size", offsetof(BacklaneFontStateV1, struct_size)},
         {"flags", offsetof(BacklaneFontStateV1, flags)},
         {"effective_size_pixels", offsetof(BacklaneFontStateV1, effective_size_pixels)},
         {"scale", offsetof(BacklaneFontStateV1, scale)},
         {"device_generation", offsetof(BacklaneFontStateV1, device_generation)},
         {"ready", offsetof(BacklaneFontStateV1, ready)},
         {"reserved", offsetof(BacklaneFontStateV1, reserved)}},
        false);
    AppendStruct(
        output,
        "BacklaneTextureRequestV1",
        sizeof(BacklaneTextureRequestV1),
        alignof(BacklaneTextureRequestV1),
        {{"struct_size", offsetof(BacklaneTextureRequestV1, struct_size)},
         {"flags", offsetof(BacklaneTextureRequestV1, flags)},
         {"relative_path", offsetof(BacklaneTextureRequestV1, relative_path)},
         {"encoded_bytes", offsetof(BacklaneTextureRequestV1, encoded_bytes)},
         {"format", offsetof(BacklaneTextureRequestV1, format)},
         {"width", offsetof(BacklaneTextureRequestV1, width)},
         {"height", offsetof(BacklaneTextureRequestV1, height)},
         {"reserved", offsetof(BacklaneTextureRequestV1, reserved)}},
        false);
    AppendStruct(
        output,
        "BacklaneTextureStateV1",
        sizeof(BacklaneTextureStateV1),
        alignof(BacklaneTextureStateV1),
        {{"struct_size", offsetof(BacklaneTextureStateV1, struct_size)},
         {"flags", offsetof(BacklaneTextureStateV1, flags)},
         {"width", offsetof(BacklaneTextureStateV1, width)},
         {"height", offsetof(BacklaneTextureStateV1, height)},
         {"device_generation", offsetof(BacklaneTextureStateV1, device_generation)},
         {"byte_size", offsetof(BacklaneTextureStateV1, byte_size)}},
        false);
    AppendStruct(
        output,
        "BacklaneInputSnapshotV1",
        sizeof(BacklaneInputSnapshotV1),
        alignof(BacklaneInputSnapshotV1),
        {{"struct_size", offsetof(BacklaneInputSnapshotV1, struct_size)},
         {"modifiers", offsetof(BacklaneInputSnapshotV1, modifiers)},
         {"sequence", offsetof(BacklaneInputSnapshotV1, sequence)},
         {"timestamp_milliseconds", offsetof(BacklaneInputSnapshotV1, timestamp_milliseconds)},
         {"mouse_x", offsetof(BacklaneInputSnapshotV1, mouse_x)},
         {"mouse_y", offsetof(BacklaneInputSnapshotV1, mouse_y)},
         {"mouse_wheel", offsetof(BacklaneInputSnapshotV1, mouse_wheel)},
         {"capture_flags", offsetof(BacklaneInputSnapshotV1, capture_flags)},
         {"keys", offsetof(BacklaneInputSnapshotV1, keys)},
         {"mouse_buttons", offsetof(BacklaneInputSnapshotV1, mouse_buttons)},
         {"reserved", offsetof(BacklaneInputSnapshotV1, reserved)}},
        false);
    AppendStruct(
        output,
        "BacklaneHotkeySpecV1",
        sizeof(BacklaneHotkeySpecV1),
        alignof(BacklaneHotkeySpecV1),
        {{"struct_size", offsetof(BacklaneHotkeySpecV1, struct_size)},
         {"modifiers", offsetof(BacklaneHotkeySpecV1, modifiers)},
         {"virtual_key", offsetof(BacklaneHotkeySpecV1, virtual_key)},
         {"flags", offsetof(BacklaneHotkeySpecV1, flags)},
         {"id", offsetof(BacklaneHotkeySpecV1, id)}},
        false);
    AppendStruct(
        output,
        "BacklaneWindowServiceV1",
        sizeof(BacklaneWindowServiceV1),
        alignof(BacklaneWindowServiceV1),
        {{"struct_size", offsetof(BacklaneWindowServiceV1, struct_size)},
         {"service_version", offsetof(BacklaneWindowServiceV1, service_version)},
         {"user", offsetof(BacklaneWindowServiceV1, user)},
         {"register_window", offsetof(BacklaneWindowServiceV1, register_window)},
         {"release_window", offsetof(BacklaneWindowServiceV1, release_window)},
         {"set_open", offsetof(BacklaneWindowServiceV1, set_open)},
         {"toggle", offsetof(BacklaneWindowServiceV1, toggle)},
         {"state", offsetof(BacklaneWindowServiceV1, state)},
         {"begin", offsetof(BacklaneWindowServiceV1, begin)},
         {"end", offsetof(BacklaneWindowServiceV1, end)}},
        false);
    AppendStruct(
        output,
        "BacklaneFontServiceV1",
        sizeof(BacklaneFontServiceV1),
        alignof(BacklaneFontServiceV1),
        {{"struct_size", offsetof(BacklaneFontServiceV1, struct_size)},
         {"service_version", offsetof(BacklaneFontServiceV1, service_version)},
         {"user", offsetof(BacklaneFontServiceV1, user)},
         {"request", offsetof(BacklaneFontServiceV1, request)},
         {"release", offsetof(BacklaneFontServiceV1, release)},
         {"state", offsetof(BacklaneFontServiceV1, state)},
         {"push", offsetof(BacklaneFontServiceV1, push)},
         {"pop", offsetof(BacklaneFontServiceV1, pop)}},
        false);
    AppendStruct(
        output,
        "BacklaneTextureServiceV1",
        sizeof(BacklaneTextureServiceV1),
        alignof(BacklaneTextureServiceV1),
        {{"struct_size", offsetof(BacklaneTextureServiceV1, struct_size)},
         {"service_version", offsetof(BacklaneTextureServiceV1, service_version)},
         {"user", offsetof(BacklaneTextureServiceV1, user)},
         {"request", offsetof(BacklaneTextureServiceV1, request)},
         {"release", offsetof(BacklaneTextureServiceV1, release)},
         {"state", offsetof(BacklaneTextureServiceV1, state)},
         {"draw", offsetof(BacklaneTextureServiceV1, draw)},
         {"draw_overlay", offsetof(BacklaneTextureServiceV1, draw_overlay)}},
        false);
    AppendStruct(
        output,
        "BacklaneGpuTextureServiceV1",
        sizeof(BacklaneGpuTextureServiceV1),
        alignof(BacklaneGpuTextureServiceV1),
        {{"struct_size", offsetof(BacklaneGpuTextureServiceV1, struct_size)},
         {"service_version", offsetof(BacklaneGpuTextureServiceV1, service_version)},
         {"user", offsetof(BacklaneGpuTextureServiceV1, user)},
         {"request_shared_d3d12", offsetof(BacklaneGpuTextureServiceV1, request_shared_d3d12)},
         {"read_rgba8", offsetof(BacklaneGpuTextureServiceV1, read_rgba8)}},
        false);
    AppendStruct(
        output,
        "BacklaneInputServiceV1",
        sizeof(BacklaneInputServiceV1),
        alignof(BacklaneInputServiceV1),
        {{"struct_size", offsetof(BacklaneInputServiceV1, struct_size)},
         {"service_version", offsetof(BacklaneInputServiceV1, service_version)},
         {"user", offsetof(BacklaneInputServiceV1, user)},
         {"snapshot", offsetof(BacklaneInputServiceV1, snapshot)},
         {"was_pressed", offsetof(BacklaneInputServiceV1, was_pressed)},
         {"register_hotkey", offsetof(BacklaneInputServiceV1, register_hotkey)},
         {"release_hotkey", offsetof(BacklaneInputServiceV1, release_hotkey)},
         {"capture_state", offsetof(BacklaneInputServiceV1, capture_state)}},
        false);
    AppendStruct(
        output,
        "BacklaneLocalizationServiceV1",
        sizeof(BacklaneLocalizationServiceV1),
        alignof(BacklaneLocalizationServiceV1),
        {{"struct_size", offsetof(BacklaneLocalizationServiceV1, struct_size)},
         {"service_version", offsetof(BacklaneLocalizationServiceV1, service_version)},
         {"user", offsetof(BacklaneLocalizationServiceV1, user)},
         {"locale", offsetof(BacklaneLocalizationServiceV1, locale)},
         {"translate", offsetof(BacklaneLocalizationServiceV1, translate)}},
        false);
    AppendStruct(
        output,
        "BacklaneUe5BuildServiceV1",
        sizeof(BacklaneUe5BuildServiceV1),
        alignof(BacklaneUe5BuildServiceV1),
        {{"struct_size", offsetof(BacklaneUe5BuildServiceV1, struct_size)},
         {"service_version", offsetof(BacklaneUe5BuildServiceV1, service_version)},
         {"user", offsetof(BacklaneUe5BuildServiceV1, user)},
         {"build_id", offsetof(BacklaneUe5BuildServiceV1, build_id)},
         {"profile_hash", offsetof(BacklaneUe5BuildServiceV1, profile_hash)},
         {"feature_state", offsetof(BacklaneUe5BuildServiceV1, feature_state)}},
        false);
    AppendStruct(
        output,
        "BacklaneUe5AhudFrameV1",
        sizeof(BacklaneUe5AhudFrameV1),
        alignof(BacklaneUe5AhudFrameV1),
        {{"struct_size", offsetof(BacklaneUe5AhudFrameV1, struct_size)},
         {"flags", offsetof(BacklaneUe5AhudFrameV1, flags)},
         {"user", offsetof(BacklaneUe5AhudFrameV1, user)},
         {"viewport_width", offsetof(BacklaneUe5AhudFrameV1, viewport_width)},
         {"viewport_height", offsetof(BacklaneUe5AhudFrameV1, viewport_height)},
         {"project", offsetof(BacklaneUe5AhudFrameV1, project)},
         {"measure_text", offsetof(BacklaneUe5AhudFrameV1, measure_text)},
         {"draw_text", offsetof(BacklaneUe5AhudFrameV1, draw_text)},
         {"draw_line", offsetof(BacklaneUe5AhudFrameV1, draw_line)},
         {"draw_rect", offsetof(BacklaneUe5AhudFrameV1, draw_rect)}},
        false);
    AppendStruct(
        output,
        "BacklaneUe5AhudServiceV1",
        sizeof(BacklaneUe5AhudServiceV1),
        alignof(BacklaneUe5AhudServiceV1),
        {{"struct_size", offsetof(BacklaneUe5AhudServiceV1, struct_size)},
         {"service_version", offsetof(BacklaneUe5AhudServiceV1, service_version)},
         {"user", offsetof(BacklaneUe5AhudServiceV1, user)},
         {"subscribe", offsetof(BacklaneUe5AhudServiceV1, subscribe)},
         {"unsubscribe", offsetof(BacklaneUe5AhudServiceV1, unsubscribe)}},
        false);
    AppendStruct(
        output,
        "BacklaneUe5ProcessEventServiceV1",
        sizeof(BacklaneUe5ProcessEventServiceV1),
        alignof(BacklaneUe5ProcessEventServiceV1),
        {{"struct_size", offsetof(BacklaneUe5ProcessEventServiceV1, struct_size)},
         {"service_version", offsetof(BacklaneUe5ProcessEventServiceV1, service_version)},
         {"user", offsetof(BacklaneUe5ProcessEventServiceV1, user)},
         {"subscribe", offsetof(BacklaneUe5ProcessEventServiceV1, subscribe)},
         {"unsubscribe", offsetof(BacklaneUe5ProcessEventServiceV1, unsubscribe)},
         {"invoke", offsetof(BacklaneUe5ProcessEventServiceV1, invoke)}},
        false);
    AppendStruct(
        output,
        "BacklaneUe5FrameworkServiceV1",
        sizeof(BacklaneUe5FrameworkServiceV1),
        alignof(BacklaneUe5FrameworkServiceV1),
        {{"struct_size", offsetof(BacklaneUe5FrameworkServiceV1, struct_size)},
         {"service_version", offsetof(BacklaneUe5FrameworkServiceV1, service_version)},
         {"user", offsetof(BacklaneUe5FrameworkServiceV1, user)},
         {"game_thread_id", offsetof(BacklaneUe5FrameworkServiceV1, game_thread_id)},
         {"tick_sequence", offsetof(BacklaneUe5FrameworkServiceV1, tick_sequence)},
         {"is_game_thread", offsetof(BacklaneUe5FrameworkServiceV1, is_game_thread)}},
        false);
    AppendStruct(
        output,
        "BacklaneUe5NamesServiceV1",
        sizeof(BacklaneUe5NamesServiceV1),
        alignof(BacklaneUe5NamesServiceV1),
        {{"struct_size", offsetof(BacklaneUe5NamesServiceV1, struct_size)},
         {"service_version", offsetof(BacklaneUe5NamesServiceV1, service_version)},
         {"user", offsetof(BacklaneUe5NamesServiceV1, user)},
         {"resolve_utf8", offsetof(BacklaneUe5NamesServiceV1, resolve_utf8)},
         {"resolve_ftext_utf8", offsetof(BacklaneUe5NamesServiceV1, resolve_ftext_utf8)}},
        false);
    AppendStruct(output, "BacklaneModEntryV1", sizeof(BacklaneModEntryV1), alignof(BacklaneModEntryV1),
        {{"struct_size", offsetof(BacklaneModEntryV1, struct_size)},
         {"enabled", offsetof(BacklaneModEntryV1, enabled)},
         {"disabled_files", offsetof(BacklaneModEntryV1, disabled_files)},
         {"index_complete", offsetof(BacklaneModEntryV1, index_complete)},
         {"key", offsetof(BacklaneModEntryV1, key)},
         {"name", offsetof(BacklaneModEntryV1, name)},
         {"vehicles", offsetof(BacklaneModEntryV1, vehicles)},
         {"analysis_error", offsetof(BacklaneModEntryV1, analysis_error)},
         {"resource_groups", offsetof(BacklaneModEntryV1, resource_groups)},
         {"parent_folder", offsetof(BacklaneModEntryV1, parent_folder)}}, false);
    AppendStruct(output, "BacklaneModsServiceV1", sizeof(BacklaneModsServiceV1), alignof(BacklaneModsServiceV1),
        {{"struct_size", offsetof(BacklaneModsServiceV1, struct_size)},
         {"service_version", offsetof(BacklaneModsServiceV1, service_version)},
         {"user", offsetof(BacklaneModsServiceV1, user)},
         {"compatibility_mode", offsetof(BacklaneModsServiceV1, compatibility_mode)},
         {"enumerate", offsetof(BacklaneModsServiceV1, enumerate)},
         {"set_enabled", offsetof(BacklaneModsServiceV1, set_enabled)},
         {"assets", offsetof(BacklaneModsServiceV1, assets)},
         {"synchronize", offsetof(BacklaneModsServiceV1, synchronize)},
         {"prepare_world_reload", offsetof(BacklaneModsServiceV1, prepare_world_reload)},
         {"commit_world_reload", offsetof(BacklaneModsServiceV1, commit_world_reload)},
         {"finish_world_reload", offsetof(BacklaneModsServiceV1, finish_world_reload)}}, false);
    AppendStruct(output, "BacklaneUe5AssetsServiceV1", sizeof(BacklaneUe5AssetsServiceV1),
        alignof(BacklaneUe5AssetsServiceV1),
        {{"struct_size", offsetof(BacklaneUe5AssetsServiceV1, struct_size)},
         {"service_version", offsetof(BacklaneUe5AssetsServiceV1, service_version)},
         {"user", offsetof(BacklaneUe5AssetsServiceV1, user)},
         {"prepare_class", offsetof(BacklaneUe5AssetsServiceV1, prepare_class)},
         {"enumerate_derived", offsetof(BacklaneUe5AssetsServiceV1, enumerate_derived)},
         {"prepare_string_table", offsetof(BacklaneUe5AssetsServiceV1, prepare_string_table)},
         {"enumerate_string_table", offsetof(BacklaneUe5AssetsServiceV1, enumerate_string_table)}}, false);
    AppendStruct(
        output,
        "BacklaneUe5ObjectSnapshotV1",
        sizeof(BacklaneUe5ObjectSnapshotV1),
        alignof(BacklaneUe5ObjectSnapshotV1),
        {{"struct_size", offsetof(BacklaneUe5ObjectSnapshotV1, struct_size)},
         {"reserved", offsetof(BacklaneUe5ObjectSnapshotV1, reserved)},
         {"handle", offsetof(BacklaneUe5ObjectSnapshotV1, handle)},
         {"name_id", offsetof(BacklaneUe5ObjectSnapshotV1, name_id)},
         {"flags", offsetof(BacklaneUe5ObjectSnapshotV1, flags)}},
        false);
    AppendStruct(
        output,
        "BacklaneUe5ObjectsServiceV1",
        sizeof(BacklaneUe5ObjectsServiceV1),
        alignof(BacklaneUe5ObjectsServiceV1),
        {{"struct_size", offsetof(BacklaneUe5ObjectsServiceV1, struct_size)},
         {"service_version", offsetof(BacklaneUe5ObjectsServiceV1, service_version)},
         {"user", offsetof(BacklaneUe5ObjectsServiceV1, user)},
         {"generation", offsetof(BacklaneUe5ObjectsServiceV1, generation)},
         {"count", offsetof(BacklaneUe5ObjectsServiceV1, count)},
         {"snapshot_at", offsetof(BacklaneUe5ObjectsServiceV1, snapshot_at)},
         {"snapshot_by_handle",
          offsetof(BacklaneUe5ObjectsServiceV1, snapshot_by_handle)},
         {"find_exact", offsetof(BacklaneUe5ObjectsServiceV1, find_exact)}},
        false);
    AppendStruct(
        output,
        "BacklaneUe5WorldSnapshotV1",
        sizeof(BacklaneUe5WorldSnapshotV1),
        alignof(BacklaneUe5WorldSnapshotV1),
        {{"struct_size", offsetof(BacklaneUe5WorldSnapshotV1, struct_size)},
         {"reserved", offsetof(BacklaneUe5WorldSnapshotV1, reserved)},
         {"handle", offsetof(BacklaneUe5WorldSnapshotV1, handle)},
         {"change_sequence", offsetof(BacklaneUe5WorldSnapshotV1, change_sequence)},
         {"name_id", offsetof(BacklaneUe5WorldSnapshotV1, name_id)},
         {"flags", offsetof(BacklaneUe5WorldSnapshotV1, flags)}},
        false);
    AppendStruct(
        output,
        "BacklaneUe5WorldServiceV1",
        sizeof(BacklaneUe5WorldServiceV1),
        alignof(BacklaneUe5WorldServiceV1),
        {{"struct_size", offsetof(BacklaneUe5WorldServiceV1, struct_size)},
         {"service_version", offsetof(BacklaneUe5WorldServiceV1, service_version)},
         {"user", offsetof(BacklaneUe5WorldServiceV1, user)},
         {"current", offsetof(BacklaneUe5WorldServiceV1, current)},
         {"snapshot", offsetof(BacklaneUe5WorldServiceV1, snapshot)}},
        false);
    AppendStruct(
        output,
        "BacklaneUe5StreamingSourceOverrideV1",
        sizeof(BacklaneUe5StreamingSourceOverrideV1),
        alignof(BacklaneUe5StreamingSourceOverrideV1),
        {{"struct_size", offsetof(BacklaneUe5StreamingSourceOverrideV1, struct_size)},
         {"flags", offsetof(BacklaneUe5StreamingSourceOverrideV1, flags)},
         {"position", offsetof(BacklaneUe5StreamingSourceOverrideV1, position)},
         {"rotation", offsetof(BacklaneUe5StreamingSourceOverrideV1, rotation)},
         {"duration_milliseconds",
          offsetof(BacklaneUe5StreamingSourceOverrideV1, duration_milliseconds)},
         {"reserved", offsetof(BacklaneUe5StreamingSourceOverrideV1, reserved)}},
        false);
    AppendStruct(
        output,
        "BacklaneUe5StreamingSourceServiceV1",
        sizeof(BacklaneUe5StreamingSourceServiceV1),
        alignof(BacklaneUe5StreamingSourceServiceV1),
        {{"struct_size", offsetof(BacklaneUe5StreamingSourceServiceV1, struct_size)},
         {"service_version", offsetof(BacklaneUe5StreamingSourceServiceV1, service_version)},
         {"user", offsetof(BacklaneUe5StreamingSourceServiceV1, user)},
         {"set_override", offsetof(BacklaneUe5StreamingSourceServiceV1, set_override)},
         {"clear_override", offsetof(BacklaneUe5StreamingSourceServiceV1, clear_override)}},
        true);





















































    output.append("  },\n");

    output.append("  \"services\": [\n");
    AppendService(output, BACKLANE_CORE_SERVICE_V1_ID,
        BACKLANE_CORE_SERVICE_V1_VERSION, "BacklaneCoreServiceV1", false);
    AppendService(output, BACKLANE_PLUGIN_STATE_SERVICE_V1_ID,
        BACKLANE_PLUGIN_STATE_SERVICE_V1_VERSION, "BacklanePluginStateServiceV1", false);
    AppendService(output, BACKLANE_CONFIG_SERVICE_V1_ID,
        BACKLANE_CONFIG_SERVICE_V1_VERSION, "BacklaneConfigServiceV1", false);
    AppendService(output, BACKLANE_STORAGE_SERVICE_V1_ID,
        BACKLANE_STORAGE_SERVICE_V1_VERSION, "BacklaneStorageServiceV1", false);
    AppendService(output, BACKLANE_JSON_SERVICE_V1_ID,
        BACKLANE_JSON_SERVICE_V1_VERSION, "BacklaneJsonServiceV1", false);
    AppendService(output, BACKLANE_PROFILE_SERVICE_V1_ID,
        BACKLANE_PROFILE_SERVICE_V1_VERSION, "BacklaneProfileServiceV1", false);
    AppendService(output, BACKLANE_RUNTIME_INFO_SERVICE_V1_ID,
        BACKLANE_RUNTIME_INFO_SERVICE_V1_VERSION, "BacklaneRuntimeInfoServiceV1", false);
    AppendService(output, BACKLANE_DIAGNOSTICS_SERVICE_V1_ID,
        BACKLANE_DIAGNOSTICS_SERVICE_V1_VERSION, "BacklaneDiagnosticsServiceV1", false);
    AppendService(output, BACKLANE_GAME_LIFECYCLE_SERVICE_V1_ID,
        BACKLANE_GAME_LIFECYCLE_SERVICE_V1_VERSION, "BacklaneGameLifecycleServiceV1", false);
    AppendService(output, BACKLANE_SCHEDULER_SERVICE_V1_ID,
        BACKLANE_SCHEDULER_SERVICE_V1_VERSION, "BacklaneSchedulerServiceV1", false);
    AppendService(output, BACKLANE_IPC_SERVICE_V1_ID,
        BACKLANE_IPC_SERVICE_V1_VERSION, "BacklaneIpcServiceV1", false);
    AppendService(output, BACKLANE_WEBSOCKET_SERVICE_V1_ID,
        BACKLANE_WEBSOCKET_SERVICE_V1_VERSION, "BacklaneWebSocketServiceV1", false);
    AppendService(output, BACKLANE_WEB_SERVICE_V1_ID,
        BACKLANE_WEB_SERVICE_V1_VERSION, "BacklaneWebServiceV1", false);
    AppendService(output, BACKLANE_COMMANDS_SERVICE_V1_ID,
        BACKLANE_COMMANDS_SERVICE_V1_VERSION, "BacklaneCommandsServiceV1", false);
    AppendService(output, BACKLANE_NOTIFICATIONS_SERVICE_V1_ID,
        BACKLANE_NOTIFICATIONS_SERVICE_V1_VERSION, "BacklaneNotificationsServiceV1", false);
    AppendService(output, BACKLANE_SIGNATURE_SERVICE_V1_ID,
        BACKLANE_SIGNATURE_SERVICE_V1_VERSION, "BacklaneSignatureServiceV1", false);
    AppendService(output, BACKLANE_SIGNATURE_SERVICE_V2_ID,
        BACKLANE_SIGNATURE_SERVICE_V2_VERSION, "BacklaneSignatureServiceV2", false);
    AppendService(output, BACKLANE_SIGNATURE_SERVICE_V3_ID,
        BACKLANE_SIGNATURE_SERVICE_V3_VERSION, "BacklaneSignatureServiceV3", false);
    AppendService(output, BACKLANE_HOOK_SERVICE_V1_ID,
        BACKLANE_HOOK_SERVICE_V1_VERSION, "BacklaneHookServiceV1", false);
    AppendService(output, BACKLANE_PATCH_SERVICE_V1_ID,
        BACKLANE_PATCH_SERVICE_V1_VERSION, "BacklanePatchServiceV1", false);
    AppendService(output, BACKLANE_UI_SERVICE_V1_ID,
        BACKLANE_UI_SERVICE_V1_VERSION, "BacklaneUiServiceV1", false);
    AppendService(output, BACKLANE_WINDOW_SERVICE_V1_ID,
        BACKLANE_WINDOW_SERVICE_V1_VERSION, "BacklaneWindowServiceV1", false);
    AppendService(output, BACKLANE_FONT_SERVICE_V1_ID,
        BACKLANE_FONT_SERVICE_V1_VERSION, "BacklaneFontServiceV1", false);
    AppendService(output, BACKLANE_TEXTURE_SERVICE_V1_ID,
        BACKLANE_TEXTURE_SERVICE_V1_VERSION, "BacklaneTextureServiceV1", false);
    AppendService(output, BACKLANE_GPU_TEXTURE_SERVICE_V1_ID,
        BACKLANE_GPU_TEXTURE_SERVICE_V1_VERSION, "BacklaneGpuTextureServiceV1", false);
    AppendService(output, BACKLANE_INPUT_SERVICE_V1_ID,
        BACKLANE_INPUT_SERVICE_V1_VERSION, "BacklaneInputServiceV1", false);
    AppendService(output, BACKLANE_LOCALIZATION_SERVICE_V1_ID,
        BACKLANE_LOCALIZATION_SERVICE_V1_VERSION, "BacklaneLocalizationServiceV1", false);
    AppendService(output, BACKLANE_UE5_BUILD_SERVICE_V1_ID,
        BACKLANE_UE5_BUILD_SERVICE_V1_VERSION, "BacklaneUe5BuildServiceV1", false);
    AppendService(output, BACKLANE_UE5_AHUD_SERVICE_V1_ID,
        BACKLANE_UE5_AHUD_SERVICE_V1_VERSION, "BacklaneUe5AhudServiceV1", false);
    AppendService(
        output, BACKLANE_UE5_FRAMEWORK_SERVICE_V1_ID,
        BACKLANE_UE5_FRAMEWORK_SERVICE_V1_VERSION, "BacklaneUe5FrameworkServiceV1", false);
    AppendService(output, BACKLANE_UE5_PROCESS_EVENT_SERVICE_V1_ID,
        BACKLANE_UE5_PROCESS_EVENT_SERVICE_V1_VERSION, "BacklaneUe5ProcessEventServiceV1", false);
    AppendService(output, BACKLANE_MODS_SERVICE_V1_ID, BACKLANE_MODS_SERVICE_V1_VERSION, "BacklaneModsServiceV1", false);
    AppendService(output, BACKLANE_UE5_ASSETS_SERVICE_V1_ID,
        BACKLANE_UE5_ASSETS_SERVICE_V1_VERSION, "BacklaneUe5AssetsServiceV1", false);
    AppendService(output, BACKLANE_UE5_NAMES_SERVICE_V1_ID,
        BACKLANE_UE5_NAMES_SERVICE_V1_VERSION, "BacklaneUe5NamesServiceV1", false);
    AppendService(
        output, BACKLANE_UE5_OBJECTS_SERVICE_V1_ID,
        BACKLANE_UE5_OBJECTS_SERVICE_V1_VERSION, "BacklaneUe5ObjectsServiceV1", false);
    AppendService(output, BACKLANE_UE5_WORLD_SERVICE_V1_ID,
        BACKLANE_UE5_WORLD_SERVICE_V1_VERSION, "BacklaneUe5WorldServiceV1", false);
    AppendService(output, BACKLANE_UE5_STREAMING_SOURCE_SERVICE_V1_ID,
        BACKLANE_UE5_STREAMING_SOURCE_SERVICE_V1_VERSION,
        "BacklaneUe5StreamingSourceServiceV1", true);

















    output.append("  ]\n");
    output.append("}\n");
    return output;
}

bool WriteFile(const char* path, const std::string_view contents) {
    std::ofstream stream(path, std::ios::binary | std::ios::trunc);
    if (!stream) return false;
    stream.write(contents.data(), static_cast<std::streamsize>(contents.size()));
    return stream.good();
}

bool ReadFile(const char* path, std::string& contents) {
    std::ifstream stream(path, std::ios::binary);
    if (!stream) return false;
    contents.assign(std::istreambuf_iterator<char>(stream), std::istreambuf_iterator<char>());
    return stream.good() || stream.eof();
}

void PrintUsage(const char* executable) {
    std::cerr << "Usage: " << executable << " [--write PATH | --check PATH]\n";
}

}  // namespace

int main(const int argc, char* argv[]) {
    const std::string snapshot = BuildSnapshot();
    if (argc == 1) {
        if (_setmode(_fileno(stdout), _O_BINARY) == -1) {
            std::cerr << "Failed to set stdout to binary mode\n";
            return 1;
        }
        std::cout.write(snapshot.data(), static_cast<std::streamsize>(snapshot.size()));
        return std::cout.good() ? 0 : 1;
    }
    if (argc != 3) {
        PrintUsage(argv[0]);
        return 2;
    }

    const std::string_view option(argv[1]);
    if (option == "--write") {
        if (!WriteFile(argv[2], snapshot)) {
            std::cerr << "Failed to write ABI snapshot: " << argv[2] << '\n';
            return 1;
        }
        return 0;
    }
    if (option == "--check") {
        std::string expected;
        if (!ReadFile(argv[2], expected)) {
            std::cerr << "Failed to read ABI snapshot: " << argv[2] << '\n';
            return 1;
        }
        if (expected != snapshot) {
            std::size_t offset = 0u;
            while (offset < expected.size() && offset < snapshot.size() &&
                   expected[offset] == snapshot[offset]) {
                ++offset;
            }
            std::cerr << "ABI snapshot mismatch at byte " << offset << ": " << argv[2] << '\n';
            return 1;
        }
        return 0;
    }

    PrintUsage(argv[0]);
    return 2;
}
