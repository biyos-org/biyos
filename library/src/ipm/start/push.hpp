#pragma once

#include "core/numbers.hpp"
#include "ipm/form/form.hpp"
#include "ipm/form/iterate.hpp"
#include "ipm/start/start.hpp"

#include <span>

namespace biyos::ipm
{

class Push final : public Start
{
  public:
    static constexpr Real kMagnitude = 1e-2;
    static constexpr Real kWidth = 1e-2;

  private:
    void do_point(const Form &form, std::span<Real> x) const noexcept override;
    void do_complete(const Form &form,
                     const Values &values,
                     Iterate &iterate) const noexcept override;
};

}
