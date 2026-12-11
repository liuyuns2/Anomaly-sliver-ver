#pragma once
#include "catalog.hpp"
#include <backlane/sdk/cpp.hpp>

namespace aes_keys {
// Reads only this plugin's previous atomic export through host-owned storage/JSON.
// Restored keys still undergo the same real-container verification as live keys.
KeyMap ReadSavedKeys(const BacklaneHostApiV1* host, const BacklaneStorageServiceV1* storage);
}
