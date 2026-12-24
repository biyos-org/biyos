#pragma once

#include "core/bricks/brick.hpp"
#include "core/numbers.hpp"

#include <optional>
#include <span>
#include <string_view>

namespace biyos::simplex
{

struct Limits
{
    std::span<const Real> lower;
    std::span<const Real> upper;
    std::span<const Real> allowances;
    std::span<const Real> widths;
};

struct Window
{
    Real start;
    Index steps;
};

struct Step
{
    std::optional<Index> block;
    Real length;
    Real minimum;
    Real slope;
    Real floor;
    std::span<const Index> flips;
};

class Ratio : public Brick
{
  public:
    static constexpr std::string_view kRole = "ratio";

    virtual void prepare(Index candidates) = 0;
    virtual void reset(Window window) = 0;
    virtual Step choose(std::span<const Real> values,
                        std::span<const Real> direction,
                        const Limits &limits,
                        Real slope) = 0;
};

}
