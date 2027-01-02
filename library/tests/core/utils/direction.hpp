#pragma once

#include <cfenv>

namespace biyos::test
{

inline bool rounds_up() noexcept
{
    const volatile double tiny = 0x1p-60;
    return 1.0 + tiny > 1.0;
}

class Direction
{
  public:
    explicit Direction(int direction) noexcept : kept_(std::fegetround())
    {
        std::fesetround(direction);
    }
    ~Direction() { std::fesetround(kept_); }
    Direction(const Direction &) = delete;
    Direction &operator=(const Direction &) = delete;

  private:
    int kept_;
};

}
