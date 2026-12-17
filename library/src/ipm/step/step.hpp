#pragma once

#include "core/bricks/brick.hpp"
#include "core/numbers.hpp"
#include "core/options/options.hpp"
#include "core/timing/timer.hpp"
#include "ipm/block/blocks.hpp"
#include "ipm/form/iterate.hpp"

#include <span>
#include <string_view>
#include <vector>

namespace biyos::ipm
{

struct Lengths
{
    Real primal = 0.0;
    Real dual = 0.0;
};

using Length = Real Lengths::*;

Length row_length(bool linear) noexcept;
Stride stride_of(Lengths lengths, Length rows) noexcept;

Lengths longest(const Blocks &blocks,
                std::span<const Real> u,
                std::span<const Real> du,
                std::span<const Real> w,
                std::span<const Real> dw,
                Real fraction) noexcept;

void advance(std::span<const Real> from,
             std::span<const Real> direction,
             Real length,
             std::span<Real> to) noexcept;

class Step : public Brick
{
  public:
    static constexpr std::string_view kRole = "step";
    static constexpr Option kOption = Option::IpmStep;

    void prepare(const Blocks &blocks);
    Lengths lengths(const Iterate &iterate, const Iterate &direction, Real mu, Timing timing);
    Lengths reach(const Iterate &iterate, const Iterate &direction, Real fraction, Timing timing);
    void reset(Iterate &iterate, Real mu, Timing timing);
    void reset(Iterate &iterate, std::span<const Index> entries, Real mu, Timing timing);

  private:
    virtual Lengths do_lengths(const Blocks &blocks,
                               std::span<const Real> u,
                               std::span<const Real> du,
                               std::span<const Real> w,
                               std::span<const Real> dw,
                               Real mu) const noexcept = 0;
    virtual void do_reset(const Blocks &blocks,
                          std::span<const Real> u,
                          Real mu,
                          std::span<Real> w) const noexcept = 0;

    const Blocks *blocks_ = nullptr;
    std::vector<Real> u_;
    std::vector<Real> du_;
    std::vector<Real> w_;
};

}
