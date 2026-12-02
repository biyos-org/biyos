#include "model/evaluation/differences/steps.hpp"

#include "core/numbers.hpp"
#include "core/numeric/limits.hpp"
#include "core/options/options.hpp"

#include <algorithm>
#include <cmath>
#include <concepts>
#include <cstddef>
#include <span>

namespace biyos::differences
{

namespace
{

constexpr Real kForwardPower = 0.5;
constexpr Real kCentralPower = 1.0 / 3.0;
constexpr Real kAbove = 1.0;
constexpr Real kBelow = -1.0;
constexpr Real kHalf = 0.5;
constexpr Real kTwice = 2.0;

template <typename T>
concept line = requires(const T &held, Real t) {
    { held.fits(t) } -> std::same_as<bool>;
    { held.room(t) } -> std::same_as<Real>;
    { held.exact(t) } -> std::same_as<Real>;
};

Real scale_of(Real x) noexcept
{
    return (std::max)(1.0, std::abs(x));
}

bool inside(Real x, Real lower, Real upper) noexcept
{
    return lower <= x && x <= upper;
}

class Coordinate
{
  public:
    Coordinate(Real x, Real lower, Real upper) noexcept
        : x_(x), lower_(inside(x, lower, upper) ? lower : -kInfinity),
          upper_(inside(x, lower, upper) ? upper : kInfinity)
    {
    }

    bool fits(Real t) const noexcept { return inside(x_ + t, lower_, upper_); }
    Real room(Real sign) const noexcept { return sign > 0.0 ? upper_ - x_ : x_ - lower_; }
    Real exact(Real t) const noexcept { return (x_ + t) - x_; }

  private:
    Real x_;
    Real lower_;
    Real upper_;
};

class Ray
{
  public:
    Ray(std::span<const Real> x, std::span<const Real> v, const Bounds &bounds) noexcept
        : x_(x), v_(v), bounds_(bounds)
    {
    }

    bool fits(Real t) const noexcept
    {
        for (std::size_t i = 0; i < x_.size(); ++i)
        {
            if (within(i) && !inside(x_[i] + t * v_[i], bounds_.lower[i], bounds_.upper[i]))
            {
                return false;
            }
        }
        return true;
    }

    Real room(Real sign) const noexcept
    {
        Real least = kInfinity;
        for (std::size_t i = 0; i < x_.size(); ++i)
        {
            if (within(i))
            {
                least = (std::min)(least, reach(i, sign * v_[i]));
            }
        }
        return least;
    }

    Real exact(Real t) const noexcept { return t; }

  private:
    bool within(std::size_t i) const noexcept
    {
        return inside(x_[i], bounds_.lower[i], bounds_.upper[i]);
    }

    Real reach(std::size_t i, Real speed) const noexcept
    {
        if (speed > 0.0)
        {
            return (bounds_.upper[i] - x_[i]) / speed;
        }
        if (speed < 0.0)
        {
            return (bounds_.lower[i] - x_[i]) / speed;
        }
        return kInfinity;
    }

    std::span<const Real> x_;
    std::span<const Real> v_;
    Bounds bounds_;
};

template <line Line> Real cut(const Line &held, Real sign) noexcept
{
    Real t = sign * held.room(sign);
    while (std::isfinite(t) && std::abs(t) > 0.0 && !held.fits(t))
    {
        t *= kHalf;
    }
    return held.exact(t);
}

template <line Line> Step one_sided(const Line &held, Real t) noexcept
{
    return {.form = Form::Forward, .first = held.exact(t), .second = 0.0};
}

template <line Line> Step forward(const Line &held, Real h) noexcept
{
    if (held.fits(h))
    {
        return one_sided(held, h);
    }
    if (held.fits(-h))
    {
        return one_sided(held, -h);
    }
    const Real sign = held.room(kAbove) >= held.room(kBelow) ? kAbove : kBelow;
    const Real t = cut(held, sign);
    return one_sided(held, std::abs(t) > 0.0 ? t : h);
}

template <line Line> Step central(const Line &held, Real h, Real fallback) noexcept
{
    if (held.fits(h) && held.fits(-h))
    {
        return {.form = Form::Central, .first = held.exact(h), .second = held.exact(-h)};
    }
    for (const Real sign : {kAbove, kBelow})
    {
        if (held.fits(kTwice * sign * h))
        {
            return {.form = Form::Sided,
                    .first = held.exact(sign * h),
                    .second = held.exact(kTwice * sign * h)};
        }
    }
    return forward(held, fallback);
}

template <line Line> Step step_of(const Scheme &scheme, const Line &held, Real scale) noexcept
{
    const Real h = std::pow(scheme.noise, kForwardPower) * scale;
    switch (scheme.differences)
    {
    case Differences::Forward:
        return forward(held, h);
    case Differences::Central:
        return central(held, std::pow(scheme.noise, kCentralPower) * scale, h);
    }
    return forward(held, h);
}

Real largest(std::span<const Real> values) noexcept
{
    Real norm = 0.0;
    for (const Real value : values)
    {
        norm = (std::max)(norm, std::abs(value));
    }
    return norm;
}

}

void steps_of(const Scheme &scheme,
              std::span<const Real> x,
              const Bounds &bounds,
              std::span<Step> steps) noexcept
{
    for (std::size_t j = 0; j < x.size(); ++j)
    {
        const Coordinate held(x[j], bounds.lower[j], bounds.upper[j]);
        steps[j] = step_of(scheme, held, scale_of(x[j]));
    }
}

Step step_along(const Scheme &scheme,
                std::span<const Real> x,
                std::span<const Real> v,
                const Bounds &bounds) noexcept
{
    const Ray held(x, v, bounds);
    return step_of(scheme, held, scale_of(largest(x)) / largest(v));
}

Real combine(const Step &step, Real base, Real first, Real second) noexcept
{
    const Real a = step.first;
    const Real b = step.second;
    switch (step.form)
    {
    case Form::Forward:
        return (first - base) / a;
    case Form::Central:
        return (first - second) / (a - b);
    case Form::Sided:
        return -(a + b) / (a * b) * base + b / (a * (b - a)) * first - a / (b * (b - a)) * second;
    }
    return (first - base) / a;
}

}
