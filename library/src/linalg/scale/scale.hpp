#pragma once

#include "core/bricks/brick.hpp"
#include "core/numbers.hpp"
#include "core/options/options.hpp"
#include "core/timing/timer.hpp"
#include "linalg/sparse/pattern.hpp"

#include <span>
#include <string_view>
#include <vector>

namespace biyos::linalg
{

struct Scale
{
    static constexpr Index kUnknown = -1;

    void reset(Index size);

    std::vector<Real> d;
    std::vector<Index> partners;
    Index rank = kUnknown;
};

class Scaling : public Brick
{
  public:
    static constexpr std::string_view kRole = "scale";
    static constexpr Option kOption = Option::LinalgScale;

    struct Capabilities
    {
        bool matching;
        bool rank;
    };

    virtual Capabilities capabilities() const noexcept = 0;
    virtual void prepare(Index size, Offset entries) = 0;

    void scale(const Pattern &pattern, std::span<const Real> values, Scale &result, Timing timing);

  private:
    virtual void fill(const Pattern &pattern, std::span<const Real> values, Scale &scale) = 0;
};

Real largest_scaled(const Pattern &pattern,
                    std::span<const Real> values,
                    std::span<const Real> scale);
void column_largest(const Pattern &pattern,
                    std::span<const Real> values,
                    std::span<const Real> scale,
                    std::span<Real> largest);

}
