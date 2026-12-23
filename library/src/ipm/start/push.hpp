#pragma once

#include "core/numbers.hpp"
#include "ipm/form/form.hpp"
#include "ipm/start/start.hpp"

#include <span>

namespace biyos::ipm
{

class Push final : public Start
{
  private:
    void do_point(const Form &form, std::span<Real> x) const noexcept override;
};

}
