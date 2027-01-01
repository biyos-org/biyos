#pragma once

#include <cstddef>
#include <new>

namespace biyos::test
{

std::size_t allocations() noexcept;
std::size_t allocated_bytes() noexcept;
void fail_after(std::size_t successes) noexcept;
void stop_failing() noexcept;
void watch(std::size_t floor) noexcept;
std::size_t held() noexcept;
std::size_t most() noexcept;

struct PendingFailure
{
    explicit PendingFailure(std::size_t successes) noexcept { fail_after(successes); }
    PendingFailure(const PendingFailure &) = delete;
    PendingFailure &operator=(const PendingFailure &) = delete;
    ~PendingFailure() { stop_failing(); }
};

template <typename Action> bool exhausted(std::size_t successes, Action action)
{
    const PendingFailure failure(successes);
    try
    {
        action();
    }
    catch (const std::bad_alloc &)
    {
        return true;
    }
    return false;
}

template <typename Action> std::size_t failures(std::size_t attempts, Action action)
{
    std::size_t successes = 0;
    while (successes < attempts && exhausted(successes, action))
    {
        ++successes;
    }
    return successes;
}

}
