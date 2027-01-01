#pragma once

#include "core/bricks/brick.hpp"
#include "core/numbers.hpp"
#include "core/numeric/tolerances.hpp"
#include "linalg/dense/diagonal.hpp"
#include "linalg/dense/tile.hpp"
#include "linalg/factor/factor.hpp"
#include "linalg/kernel/kernel.hpp"

#include <memory>
#include <optional>
#include <span>
#include <string_view>

namespace biyos::linalg
{

using Signs = std::span<const signed char>;

struct Front
{
    Tile<Real> values;
    Index summed;
    std::span<const Real> references = {};
    Index delayed = 0;
};

struct Counts
{
    Index positive;
    Index negative;
    Index zero;
    Index pairs;
    Index perturbed;
    Index nonfinite;
    Index weak;
};

struct Elimination
{
    Index count;
    std::span<const Index> permutation;
    Diagonal d;
    Counts counts;
    Report::Claim claim = Report::Claim::None;
};

class Pivoting : public Brick
{
  public:
    static constexpr std::string_view kRole = "pivot";

    struct Capabilities
    {
        bool delays;
        bool perturbs;
        bool certified = false;
    };

    struct Settings
    {
        Real u;
        Real small;
        Real delta;
        std::optional<Real> weak = {};
    };

    virtual Capabilities capabilities() const noexcept = 0;
    virtual void prepare(Index largest) = 0;
    virtual std::unique_ptr<Pivoting> fresh() const = 0;

    Elimination eliminate(Kernel &kernel, Front front, Signs signs, const Settings &settings);

  private:
    virtual Elimination do_eliminate(Kernel &kernel,
                                     Front front,
                                     Signs signs,
                                     const Settings &settings) = 0;
};

Pivoting::Settings settings_of(const Tolerances &tolerances);

}
