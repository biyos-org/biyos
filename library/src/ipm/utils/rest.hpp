#pragma once

#include "core/numbers.hpp"
#include "core/numeric/limits.hpp"
#include "core/stopping/stopping.hpp"

namespace biyos::ipm
{

class Rest
{
  public:
    void watch(const stopping::Errors &errors) noexcept;
    void note(bool silent) noexcept;
    bool reached() const noexcept;
    void clear() noexcept;

  private:
    static constexpr stopping::Errors kUnseen{kInfinity, kInfinity, kInfinity};

    stopping::Errors least_ = kUnseen;
    Index steps_ = 0;
};

}
