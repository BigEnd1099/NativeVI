#pragma once
#include <atomic>

namespace nvi::core {

class OnlineGuard {
public:
    void set_online_detected(bool online) noexcept { online_.store(online, std::memory_order_release); }
    [[nodiscard]] bool is_blocked() const noexcept { return online_.load(std::memory_order_acquire); }

private:
    std::atomic<bool> online_{false};
};

} // namespace nvi::core
