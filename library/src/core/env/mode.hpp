#pragma once

#include <cstdint>

namespace biyos
{

class Mode
{
  public:
    static Mode current() noexcept;
    void apply() const noexcept;

  private:
    std::uint64_t controls_ = 0;
};

}
