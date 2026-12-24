#pragma once

#include "core/basis/status.hpp"
#include "core/numbers.hpp"

#include <span>
#include <vector>

namespace biyos::simplex
{

inline constexpr Index kVacant = -1;

struct Exchange
{
    Index position;
    Index entering;
    basis::Status leaving;
};

class Basis
{
  public:
    Basis(Index rows, std::vector<basis::Status> statuses);

    std::span<const basis::Status> statuses() const noexcept;
    std::span<const Index> header() const noexcept;
    Index logical(Index row) const noexcept;
    void move(Index variable, basis::Status status);
    void exchange(const Exchange &change);
    void fill(Index position, Index entering);

  private:
    Index held_at(Index position) const;
    void check_nonbasic(Index variable) const;
    void hold(Index position, Index entering) noexcept;

    std::vector<basis::Status> statuses_;
    std::vector<Index> header_;
};

}
