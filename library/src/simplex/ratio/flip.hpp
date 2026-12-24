#pragma once

#include "core/numbers.hpp"
#include "simplex/ratio/ratio.hpp"

#include <cstddef>
#include <span>
#include <vector>

namespace biyos
{
class Lookup;
}

namespace biyos::simplex
{

class Flip final : public Ratio
{
  public:
    explicit Flip(const Lookup &lookup);

    void prepare(Index candidates) override;
    void reset(Window window) override;
    Step choose(std::span<const Real> values,
                std::span<const Real> direction,
                const Limits &limits,
                Real slope) override;

  private:
    struct Mover
    {
        Index position;
        Real exact;
        Real tolerant;
        Real magnitude;
        Real allowance;
        Real width;
    };

    struct Group
    {
        Real drop;
        std::size_t size;
        std::size_t pivot;
    };

    Real advance() noexcept;
    Real gather(std::span<const Real> values,
                std::span<const Real> direction,
                const Limits &limits,
                Real floor);
    Real nearest() const noexcept;
    Group grouped(Real bound) const noexcept;
    void flip(Real bound);

    Real small_;
    Real start_ = 1.0;
    Real growth_ = 0.0;
    Real theta_ = 1.0;
    Index steps_ = 0;
    Index taken_ = 0;
    std::vector<Mover> movers_;
    std::vector<Index> flips_;
};

}
