#pragma once

#include "backlane/sdk/backlane_sdk.h"

#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <mutex>
#include <optional>

namespace backlane {

struct UiServiceSnapshot {
    const BacklaneUiServiceV1* service{};
    std::uint64_t generation{};

    [[nodiscard]] explicit operator bool() const noexcept { return service != nullptr; }
};

class UiServiceRegistry final {
public:
    [[nodiscard]] bool Publish(const BacklaneUiServiceV1* service) noexcept;
    void Withdraw(const BacklaneUiServiceV1* service) noexcept;
    [[nodiscard]] UiServiceSnapshot Query(std::uint32_t minimum_version = 1) const noexcept;
    [[nodiscard]] UiServiceSnapshot WaitFor(
        std::uint32_t minimum_version,
        std::chrono::milliseconds timeout) const noexcept;

private:
    mutable std::mutex mutex_;
    mutable std::condition_variable condition_;
    const BacklaneUiServiceV1* service_{};
    std::uint64_t generation_{};
};

}  // namespace backlane
