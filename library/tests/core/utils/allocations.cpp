#include "allocations.hpp"

#include <algorithm>
#include <array>
#include <atomic>
#include <cstddef>
#include <cstdlib>
#include <mutex>
#include <new>

namespace
{

std::atomic<std::size_t> n{0};
std::atomic<std::size_t> bytes{0};
std::atomic<std::size_t> remaining{0};
std::atomic<std::size_t> least{0};
std::mutex guard;
std::array<void *, 64> watched{};
std::size_t highest = 0;

std::size_t alive() noexcept
{
    return watched.size() - static_cast<std::size_t>(std::ranges::count(watched, nullptr));
}

void keep(void *memory, std::size_t size) noexcept
{
    const std::size_t floor = least.load();
    if (memory == nullptr || floor == 0 || size < floor)
    {
        return;
    }
    const std::lock_guard lock(guard);
    const auto slot = std::ranges::find(watched, nullptr);
    if (slot == watched.end())
    {
        std::abort();
    }
    *slot = memory;
    highest = (std::max)(highest, alive());
}

void release(void *memory) noexcept
{
    if (memory == nullptr || least.load() == 0)
    {
        return;
    }
    const std::lock_guard lock(guard);
    const auto found = std::ranges::find(watched, memory);
    if (found != watched.end())
    {
        *found = nullptr;
    }
}

void *counted(std::size_t size) noexcept
{
    ++n;
    bytes += size;
    void *memory = std::malloc(size == 0 ? 1 : size);
    keep(memory, size);
    return memory;
}

void discard(void *memory) noexcept
{
    release(memory);
    std::free(memory);
}

bool due() noexcept
{
    const std::size_t left = remaining.load();
    if (left == 0)
    {
        return false;
    }
    remaining.store(left - 1);
    return left == 1;
}

void *allocate(std::size_t size)
{
    if (due())
    {
        throw std::bad_alloc();
    }
    void *memory = counted(size);
    if (memory == nullptr)
    {
        throw std::bad_alloc();
    }
    return memory;
}

}

std::size_t biyos::test::allocations() noexcept
{
    return n.load();
}

std::size_t biyos::test::allocated_bytes() noexcept
{
    return bytes.load();
}

void biyos::test::fail_after(std::size_t successes) noexcept
{
    remaining.store(successes + 1);
}

void biyos::test::stop_failing() noexcept
{
    remaining.store(0);
}

void biyos::test::watch(std::size_t floor) noexcept
{
    const std::lock_guard lock(guard);
    watched.fill(nullptr);
    highest = 0;
    least.store(floor);
}

std::size_t biyos::test::held() noexcept
{
    const std::lock_guard lock(guard);
    return alive();
}

std::size_t biyos::test::most() noexcept
{
    const std::lock_guard lock(guard);
    return highest;
}

void *operator new(std::size_t size)
{
    return allocate(size);
}

void *operator new[](std::size_t size)
{
    return allocate(size);
}

void *operator new(std::size_t size, const std::nothrow_t &) noexcept
{
    return counted(size);
}

void *operator new[](std::size_t size, const std::nothrow_t &) noexcept
{
    return counted(size);
}

void operator delete(void *memory) noexcept
{
    discard(memory);
}

void operator delete[](void *memory) noexcept
{
    discard(memory);
}

void operator delete(void *memory, std::size_t) noexcept
{
    discard(memory);
}

void operator delete[](void *memory, std::size_t) noexcept
{
    discard(memory);
}

void operator delete(void *memory, const std::nothrow_t &) noexcept
{
    discard(memory);
}

void operator delete[](void *memory, const std::nothrow_t &) noexcept
{
    discard(memory);
}
