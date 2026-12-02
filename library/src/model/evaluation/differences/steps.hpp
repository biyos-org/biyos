#pragma once

#include "core/numbers.hpp"
#include "core/options/options.hpp"

#include <span>

namespace biyos::differences
{

enum class Form
{
    Forward,
    Central,
    Sided,
};

struct Step
{
    Form form;
    Real first;
    Real second;
};

struct Bounds
{
    std::span<const Real> lower;
    std::span<const Real> upper;
};

struct Scheme
{
    Differences differences;
    Real noise;
};

void steps_of(const Scheme &scheme,
              std::span<const Real> x,
              const Bounds &bounds,
              std::span<Step> steps) noexcept;
Step step_along(const Scheme &scheme,
                std::span<const Real> x,
                std::span<const Real> v,
                const Bounds &bounds) noexcept;
Real combine(const Step &step, Real base, Real first, Real second) noexcept;

}
