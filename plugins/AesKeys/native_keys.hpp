#pragma once
#include "catalog.hpp"
#include <backlane/sdk/profile.hpp>

namespace aes_keys {
class NativeKeys final {
public:
    bool Load(const BacklaneHostApiV1* host);
    bool Query(const Guid& guid, Key& key) noexcept;
    const std::string& Error() const noexcept { return error_; }
private:
    std::uintptr_t manager_{}, try_get_{};
    std::string error_;
};
} // namespace aes_keys
