#pragma once

#include "core/numbers.hpp"
#include "core/timing/timer.hpp"
#include "ipm/form/form.hpp"
#include "ipm/form/iterate.hpp"
#include "ipm/start/start.hpp"

#include <span>

namespace biyos::ipm
{

class Push final : public Start
{
  private:
    void do_point(const Form &form, std::span<Real> x) const noexcept override;
    void do_complete(const Form &form,
                     const Values &values,
                     Iterate &iterate,
                     Timing timing) noexcept override;
};

}
