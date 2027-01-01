#pragma once

#include "core/bricks/brick.hpp"
#include "core/numbers.hpp"
#include "core/options/options.hpp"
#include "core/timing/timer.hpp"
#include "ipm/block/blocks.hpp"
#include "ipm/form/iterate.hpp"
#include "ipm/step/step.hpp"

#include <cstddef>
#include <span>
#include <string_view>
#include <vector>

namespace biyos::ipm
{

struct Subproblem
{
    std::span<const Real> u;
    std::span<const Real> w;
    Real stationarity;
    Real primal;
    Real scale;
    Real threshold;
    Real error;
    std::span<const Real> rounding = {};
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

enum class Mode
{
    Free,
    Monotone,
};

std::string_view name_of(Mode mode) noexcept;

class Barrier : public Brick
{
  public:
    static constexpr std::string_view kRole = "barrier";
    static constexpr Option kOption = Option::IpmBarrier;
    static constexpr Real kStart = 0.1;
    static constexpr Real kLinear = 0.2;
    static constexpr Real kPower = 1.5;
    static constexpr Real kAccuracy = 10.0;

    void prepare(const Blocks &blocks);
    virtual Real start() const noexcept = 0;
    virtual Mode mode() const noexcept;
    virtual bool clipped() const noexcept;
    Shift update(Real mu, const Subproblem &subproblem, Probe &probe, Timing timing);
    Shift rested(Real mu, const Subproblem &subproblem);
    Shift accepted(Real mu);
    Shift restored(Real mu);
    void reset() noexcept;

  protected:
    const Blocks &blocks() const noexcept;
    Real error_of(const Subproblem &subproblem, Real mu) noexcept;
    Real decrease(Real mu, const Subproblem &subproblem) noexcept;

  private:
    virtual void do_prepare(const Blocks &blocks);
    virtual Real do_update(Real mu, const Subproblem &subproblem, Probe &probe) = 0;
    virtual Real do_rested(Real mu, const Subproblem &subproblem) noexcept;
    virtual Real do_accepted(Real mu) noexcept;
    virtual Real do_restored(Real mu) noexcept;
    virtual void do_reset() noexcept;

    const Blocks *blocks_ = nullptr;
    std::vector<Real> scratch_;
};

class Adaptive : public Barrier
{
  public:
    struct Settings
    {
        Real lowest;
        Real highest;
        BarrierMode mode;
        Real ratio;
        Index window;
        Real fallback;
    };

    struct Range
    {
        Real lowest;
        Real highest;
    };

    explicit Adaptive(const Settings &settings);

    Real start() const noexcept override;
    Mode mode() const noexcept override;
    bool clipped() const noexcept override;

  protected:
    Range range(Real average, const Subproblem &subproblem) const noexcept;

  private:
    Real do_update(Real mu, const Subproblem &subproblem, Probe &probe) final;
    Real do_rested(Real mu, const Subproblem &subproblem) noexcept final;
    void do_reset() noexcept final;
    virtual Real centering(Real average, const Subproblem &subproblem, Probe &probe) = 0;

    bool failing(Real error) const noexcept;
    bool within(Real error, Real bound) const noexcept;
    Real largest() const noexcept;
    void remember(Real error) noexcept;
    Real floored(Real mu, const Subproblem &subproblem) const noexcept;
    Real fall_back(const Subproblem &subproblem) noexcept;

    Settings settings_;
    std::vector<Real> window_;
    std::size_t next_ = 0;
    std::size_t filled_ = 0;
    Mode mode_ = Mode::Free;
    bool clipped_ = false;
    Real average_ = 0.0;
};

}
