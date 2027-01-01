#pragma once

#include "core/numbers.hpp"
#include "core/timing/timer.hpp"
#include "ipm/form/form.hpp"
#include "ipm/form/iterate.hpp"
#include "ipm/form/problem.hpp"
#include "ipm/restore/restore.hpp"

#include <span>

namespace biyos::ipm
{

class Unrestored final : public Restoration
{
  private:
    Problem *do_prepare(Form &form, Timing timing) override;
    Real do_start(const Entry &entry, Iterate &inner) override;
    void do_recover(const Iterate &inner,
                    std::span<Real> x,
                    std::span<Real> s,
                    Timing timing) override;
    void do_multipliers(const Iterate &inner, Iterate &outer) override;
};

}
