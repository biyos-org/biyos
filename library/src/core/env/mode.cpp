#include "core/env/mode.hpp"

#include <cstdint>

#if defined(__x86_64__) || (defined(_M_X64) && !defined(_M_ARM64EC))
#define BIYOS_MXCSR
#include <xmmintrin.h>
#elif !defined(__aarch64__)
#include <cfenv>
#endif

namespace biyos
{

namespace
{

#if defined(BIYOS_MXCSR)

constexpr unsigned kDirection = 0x6000;
constexpr unsigned kFlushedResults = 0x8000;
constexpr unsigned kFlushedOperands = 0x0040;
constexpr unsigned kCarried = kDirection | kFlushedResults | kFlushedOperands;

std::uint64_t controls() noexcept
{
    return _mm_getcsr() & kCarried;
}

void set_controls(std::uint64_t word) noexcept
{
    _mm_setcsr((_mm_getcsr() & ~kCarried) | static_cast<unsigned>(word));
}

#elif defined(__aarch64__)

constexpr std::uint64_t kDirection = 0x00C0'0000;
constexpr std::uint64_t kFlushed = 0x0108'0000;
constexpr std::uint64_t kDefaultNan = 0x0200'0000;
constexpr std::uint64_t kAlternate = 0x0000'0003;
constexpr std::uint64_t kCarried = kDirection | kFlushed | kDefaultNan | kAlternate;

std::uint64_t control_word() noexcept
{
    std::uint64_t word = 0;
    __asm__ volatile("mrs %0, fpcr" : "=r"(word));
    return word;
}

std::uint64_t controls() noexcept
{
    return control_word() & kCarried;
}

void set_controls(std::uint64_t word) noexcept
{
    const std::uint64_t whole = (control_word() & ~kCarried) | word;
    __asm__ volatile("msr fpcr, %0" : : "r"(whole));
}

#else

std::uint64_t controls() noexcept
{
    return static_cast<std::uint64_t>(std::fegetround());
}

void set_controls(std::uint64_t word) noexcept
{
    std::fesetround(static_cast<int>(word));
}

#endif

}

Mode Mode::current() noexcept
{
    Mode mode;
    mode.controls_ = controls();
    return mode;
}

void Mode::apply() const noexcept
{
    set_controls(controls_);
}

}
