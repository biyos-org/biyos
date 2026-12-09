#pragma once

#include "core/bricks/brick.hpp"
#include "core/numbers.hpp"
#include "core/options/options.hpp"
#include "core/timing/timer.hpp"
#include "ipm/block/blocks.hpp"
#include "ipm/form/iterate.hpp"
#include "ipm/step/step.hpp"

#include <span>
#include <string_view>
#include <vector>

namespace biyos::ipm
{

struct Subproblem
{
    std::span<const Real> u;
    std::span<const Real> w;
    Real infeasibility;
    Real scale;
    Real threshold;
    Real error;
};

struct Shift
{
    Real mu;
    bool changed;
};

class Probe
{
  public:
    Probe() = default;
    Probe(const Probe &) = delete;
    Probe &operator=(const Probe &) = delete;
    virtual ~Probe() = default;

    virtual const Iterate &direction(Real mu) = 0;
    virtual Lengths lengths(const Iterate &direction, Real fraction) = 0;
};

class Barrier : public Brick
{
  public:
    static constexpr std::string_view kRole = "barrier";
    static constexpr Option kOption = Option::IpmBarrier;
    static constexpr Real kLinear = 0.2;
    static constexpr Real kPower = 1.5;
    static constexpr Real kAccuracy = 10.0;

    void prepare(const Blocks &blocks);
    virtual Real start() const noexcept = 0;
    Shift update(Real mu, const Subproblem &subproblem, Probe &probe, Timing timing);
    Shift accepted(Real mu);
    Shift restored(Real mu);

  protected:
    Real error_of(const Subproblem &subproblem, Real mu) noexcept;
    Real decrease(Real mu, const Subproblem &subproblem) noexcept;

  private:
    virtual Real do_update(Real mu, const Subproblem &subproblem, Probe &probe) = 0;
    virtual Real do_accepted(Real mu) noexcept;
    virtual Real do_restored(Real mu) noexcept;

    const Blocks *blocks_ = nullptr;
    std::vector<Real> scratch_;
};

}
