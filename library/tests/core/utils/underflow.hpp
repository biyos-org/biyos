#pragma once

#include <bit>
#include <cstdint>
#include <limits>

#if defined(__x86_64__) || (defined(_M_X64) && !defined(_M_ARM64EC))
#define BIYOS_TEST_MXCSR
#include <xmmintrin.h>
#endif

namespace biyos::test
{

#if defined(BIYOS_TEST_MXCSR)

inline constexpr std::uint64_t kFlushedResults = 0x8000;
inline constexpr std::uint64_t kFlushedOperands = 0x0040;
inline constexpr std::uint64_t kInexactTrap = 0x1000;

inline std::uint64_t control_word() noexcept
{
    return _mm_getcsr();
}

inline void set_control_word(std::uint64_t word) noexcept
{
    _mm_setcsr(static_cast<unsigned>(word));
}

#elif defined(__aarch64__)

inline constexpr std::uint64_t kFlushedResults = 0x0100'0000;
inline constexpr std::uint64_t kFlushedOperands = 0x0100'0000;
inline constexpr std::uint64_t kInexactTrap = 0x0000'1000;

inline std::uint64_t control_word() noexcept
{
    std::uint64_t word = 0;
    __asm__ volatile("mrs %0, fpcr" : "=r"(word));
    return word;
}

inline void set_control_word(std::uint64_t word) noexcept
{
    __asm__ volatile("msr fpcr, %0" : : "r"(word));
}

#else

inline constexpr std::uint64_t kFlushedResults = 0;
inline constexpr std::uint64_t kFlushedOperands = 0;
inline constexpr std::uint64_t kInexactTrap = 0;

inline std::uint64_t control_word() noexcept
{
    return 0;
}

inline void set_control_word(std::uint64_t) noexcept {}

#endif

inline bool can_flush() noexcept
{
    return kFlushedResults != 0;
}

class Flipped
{
  public:
    explicit Flipped(std::uint64_t bits) noexcept : kept_(control_word())
    {
        set_control_word(kept_ ^ bits);
    }
    ~Flipped() { set_control_word(kept_); }
    Flipped(const Flipped &) = delete;
    Flipped &operator=(const Flipped &) = delete;

  private:
    std::uint64_t kept_;
};

inline bool flushes_results() noexcept
{
    const volatile double smallest = (std::numeric_limits<double>::min)();
    const volatile double half = smallest * 0.5;
    return std::bit_cast<std::uint64_t>(double{half}) == 0;
}

inline bool flushes_operands() noexcept
{
    const volatile double subnormal = 0x1p-1030;
    const volatile double large = subnormal * 0x1p600;
    return std::bit_cast<std::uint64_t>(double{large}) == 0;
}

}
