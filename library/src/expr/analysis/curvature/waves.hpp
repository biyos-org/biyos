#pragma once

#include "expr/analysis/curvature/shape.hpp"
#include "expr/analysis/intervals/interval.hpp"

#include <array>
#include <cstdint>

namespace biyos
{

struct Wave
{
    std::array<Curvature, 4> curvatures;
    std::array<Monotonicity, 4> monotonicities;
    Interval period;
    bool poles;
};

extern const Wave kSine;
extern const Wave kCosine;
extern const Wave kTangent;

bool defined_over(const Wave &shape, Interval box) noexcept;
Arcs quarters_over(Interval box) noexcept;
Arc arc_at(const Wave &shape, std::int64_t quarter) noexcept;
Profile wave(const Wave &shape, Interval child) noexcept;

}
