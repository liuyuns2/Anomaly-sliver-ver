#pragma once

#if defined(BACKLANE_USE_CONFIGURED_VERSION)
#include <backlane/sdk/configured_version.h>
#else
#define BACKLANE_SDK_VERSION_MAJOR 1u
#define BACKLANE_SDK_VERSION_MINOR 0u
#define BACKLANE_SDK_VERSION_PATCH 0u
#define BACKLANE_SDK_VERSION_STRING "1.0.0"

#define BACKLANE_PLUGIN_API_V1_MAJOR 1u
#define BACKLANE_PLUGIN_API_V1_MINOR 0u
#define BACKLANE_PLUGIN_V1_ENTRY_NAME "BacklanePluginEntryV1"
#endif
