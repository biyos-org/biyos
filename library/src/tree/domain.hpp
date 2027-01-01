#pragma once

#include "core/numbers.hpp"

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace biyos::tree
{

enum class Side : std::uint8_t
{
    Lower,
    Upper,
};

struct Change
{
    Index column;
    Side side;
    Real value;
};

struct Branch
{
    std::span<const Change> changes;
    Real estimate;
};

struct Depths
{
    Offset choices;
    Offset reach;
};

class Box
{
  public:
    Box(std::span<const Real> lower, std::span<const Real> upper);

    void check(std::span<const Change> changes);
    void reserve(std::size_t changes);
    void apply(std::span<const Change> changes);
    void undo(Index count);

    std::span<const Real> lower() const noexcept;
    std::span<const Real> upper() const noexcept;

  private:
    struct Bounds
    {
        std::vector<Real> lower;
        std::vector<Real> upper;

        Real &of(const Change &change) noexcept;
    };

    Bounds bounds_;
    Bounds draft_;
    std::vector<Change> trail_;
};

}
