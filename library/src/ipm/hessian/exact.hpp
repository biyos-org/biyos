#pragma once

#include "core/numbers.hpp"
#include "core/timing/timer.hpp"
#include "ipm/form/form.hpp"
#include "ipm/form/iterate.hpp"
#include "ipm/hessian/hessian.hpp"

#include <span>

namespace biyos::ipm
{

class Exact final : public Hessian
{
  private:
    void do_evaluate(Form &form,
                     const Iterate &iterate,
                     const Values &values,
                     std::span<const Real> weights,
                     std::span<Real> out,
                     Timing timing) override;
};

}
