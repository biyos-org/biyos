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

    void prepare(const Blocks &blocks);
    virtual Real start() const noexcept = 0;
    Real update(Real mu, const Subproblem &subproblem, Timing timing);

  protected:
    Real error_of(const Subproblem &subproblem, Real mu) noexcept;

  private:
    virtual Real do_update(Real mu, const Subproblem &subproblem) noexcept = 0;

    const Blocks *blocks_ = nullptr;
    std::vector<Real> scratch_;
};

}
