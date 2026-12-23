#pragma once

#include "core/numbers.hpp"
#include "core/numeric/limits.hpp"
#include "core/numeric/tolerances.hpp"
#include "core/timing/timer.hpp"
#include "ipm/form/pair.hpp"
#include "ipm/form/problem.hpp"
#include "ipm/pairs/pairs.hpp"

#include <array>
#include <memory>
#include <span>

namespace biyos::ipm
{

struct Gap
{
    Real total = 0.0;
    bool weak = false;
    bool open = false;
};

class Dynamic
{
  public:
    static constexpr Real kStart = 1.0;
    static constexpr Real kFactor = 10.0;
    static constexpr Real kDecrease = 0.9;
    static constexpr Real kExcess = 10.0;
    static constexpr Real kCap = 0x1p26;

    Real penalty() const noexcept;
    bool weak(const Pair &pair, const Standing &standing, std::span<const Real> x) const noexcept;
    bool raise(const Gap &gap, const Standing &standing) noexcept;

  private:
    static constexpr std::array<Real, 2> kUnseen{kInfinity, kInfinity};

    Real penalty_ = kStart;
    std::array<Real, 2> recent_ = kUnseen;
};

class Penalized;

class Penalty final : public Pairing
{
  public:
    Penalty();
    ~Penalty() override;

  private:
    Problem &do_prepare(Problem &inner,
                        std::span<const Pair> pairs,
                        const Tolerances &tolerances,
                        Timing timing) override;

    std::unique_ptr<Penalized> problem_;
};

}
