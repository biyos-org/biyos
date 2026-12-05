#pragma once

#include "core/bricks/brick.hpp"
#include "core/numbers.hpp"
#include "core/options/options.hpp"
#include "core/timing/timer.hpp"
#include "ipm/form/iterate.hpp"
#include "ipm/step/step.hpp"

#include <string_view>

namespace biyos::ipm
{

struct Accepted
{
    Lengths lengths;
    Index trials = 0;
};

class Globalization : public Brick
{
  public:
    static constexpr std::string_view kRole = "globalize";
    static constexpr Option kOption = Option::IpmGlobalize;

    Accepted accept(const Iterate &iterate,
                    const Iterate &direction,
                    Lengths lengths,
                    Timing timing);

  private:
    virtual Accepted do_accept(const Iterate &iterate,
                               const Iterate &direction,
                               Lengths lengths) = 0;
};

}
