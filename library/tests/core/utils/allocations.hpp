#pragma once

#include <cstddef>

namespace biyos::test
{

std::size_t allocations() noexcept;
std::size_t allocated_bytes() noexcept;
void fail_after(std::size_t successes) noexcept;
void stop_failing() noexcept;
void watch(std::size_t floor) noexcept;
std::size_t held() noexcept;

struct PendingFailure
{
    explicit PendingFailure(std::size_t successes) noexcept { fail_after(successes); }
    PendingFailure(const PendingFailure &) = delete;
    PendingFailure &operator=(const PendingFailure &) = delete;
    ~PendingFailure() { stop_failing(); }
};

}
