#pragma once

#include "ipm/form/iterate.hpp"
#include "ipm/globalize/globalize.hpp"
#include "ipm/step/step.hpp"

namespace biyos::ipm
{

class Unguarded final : public Globalization
{
  private:
    Accepted do_accept(const Iterate &iterate, const Iterate &direction, Lengths lengths) override;
};

}
