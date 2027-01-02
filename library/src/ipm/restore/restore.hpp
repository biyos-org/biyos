#pragma once

#include "core/bricks/brick.hpp"
#include "core/numbers.hpp"
#include "core/options/options.hpp"
#include "core/timing/timer.hpp"
#include "ipm/form/form.hpp"
#include "ipm/form/iterate.hpp"
#include "ipm/form/problem.hpp"

#include <span>
#include <string_view>

namespace biyos::ipm
{

struct Entry
{
    const Iterate &point;
    std::span<const Real> residual;
    Real mu = 0.0;
};

class Restoration : public Brick
{
  public:
    static constexpr std::string_view kRole = "restore";
    static constexpr Option kOption = Option::IpmRestore;

    Problem *prepare(Form &form, Timing timing);
    Real start(const Entry &entry, Iterate &inner);
    void recover(const Iterate &inner, std::span<Real> x, std::span<Real> s, Timing timing);
    void multipliers(const Iterate &inner, Iterate &outer);
    void recentre(const Iterate &inner, Real excess);

  private:
    virtual Problem *do_prepare(Form &form, Timing timing) = 0;
    virtual Real do_start(const Entry &entry, Iterate &inner) = 0;
    virtual void do_recover(const Iterate &inner,
                            std::span<Real> x,
                            std::span<Real> s,
                            Timing timing) = 0;
    virtual void do_multipliers(const Iterate &inner, Iterate &outer) = 0;
    virtual void do_recentre(const Iterate &, Real) {}

    bool prepared_ = false;
};

}
