#pragma once

#include "core/numbers.hpp"
#include "linalg/front/window.hpp"

namespace biyos::linalg
{

class Turns
{
  public:
    static constexpr Index kNone = -1;

    void start(Index own);
    Index next(const Window &window);

  private:
    Index own_ = 0;
    Index tried_ = 0;
};

}
