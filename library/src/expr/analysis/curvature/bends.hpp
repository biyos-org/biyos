#pragma once

#include "core/numeric/limits.hpp"
#include "expr/analysis/curvature/shape.hpp"
#include "expr/analysis/intervals/interval.hpp"

#include <cstdint>

namespace biyos
{

struct Domain
{
    Interval closure;
    bool open_lower = false;
    bool open_upper = false;
};

template <typename T> struct Split
{
    T below;
    T above;
    T across;
};

struct Bend
{
    Domain domain;
    Interval at = Interval::empty();
    bool pole = false;
    Split<Curvature> curvature;
    Split<Monotonicity> monotonicity;
};

template <typename T> constexpr Split<T> everywhere(T value) noexcept
{
    return {.below = value, .above = value, .across = value};
}

template <typename T> constexpr Split<T> split(T below, T above, T across) noexcept
{
    return {.below = below, .above = above, .across = across};
}

inline constexpr Interval kOrigin{0.0, 0.0};

inline constexpr Domain kReals{.closure = Interval::entire()};
inline constexpr Domain kNonnegatives{.closure = {0.0, kInfinity}};
inline constexpr Domain kPositives{
    .closure = {0.0, kInfinity},
    .open_lower = true,
};

extern const Bend kNegation;
extern const Bend kExp;
extern const Bend kLog;
extern const Bend kSqrt;
extern const Bend kAbs;
extern const Bend kAsin;
extern const Bend kAcos;
extern const Bend kAtan;
extern const Bend kSinh;
extern const Bend kCosh;
extern const Bend kTanh;
extern const Bend kAsinh;
extern const Bend kAcosh;
extern const Bend kAtanh;
extern const Bend kEntropy;
extern const Bend kErf;

bool defined_over(const Bend &shape, Interval box) noexcept;
Arcs arcs_over(const Bend &shape, Interval box) noexcept;
Arc arc_at(const Bend &shape, std::int64_t position) noexcept;
Profile bend(const Bend &shape, Interval child) noexcept;

}
