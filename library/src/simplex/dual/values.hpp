#pragma once

#include "core/basis/status.hpp"
#include "core/numbers.hpp"
#include "simplex/basis/factor.hpp"
#include "simplex/dual/costs.hpp"
#include "simplex/dual/sides.hpp"
#include "simplex/dual/solves.hpp"
#include "simplex/dual/stage.hpp"
#include "simplex/dual/state.hpp"
#include "simplex/outcome.hpp"
#include "simplex/ratio/ratio.hpp"
#include "simplex/run.hpp"

#include <span>

namespace biyos::simplex::dual
{

enum class Seating
{
    Shift,
    Sign,
    Keep,
};

struct Leaving
{
    Index position;
    Index variable;
    Real sign;
    basis::Status side;
    Real bound;
    Real slope;
};

class Values
{
  public:
    explicit Values(Run &run);

    void restore() noexcept;
    void absorb() noexcept;
    Next recompute(const Stage &stage, Seating seating);
    bool confirmed(Index entering, std::span<const Real> column) const noexcept;
    void move(const Bounds &bounds, const Leaving &leaving, const Step &step, const Solves &solves);

    const State &state() const noexcept;
    Limits limits() const noexcept;
    Infeasibility dual() const noexcept;
    std::span<const Real> shifts() const noexcept;

  private:
    void seat(const Bounds &bounds, Seating seating);
    void seat(const Bounds &bounds, Index variable, Seating seating);
    void rest(const Bounds &bounds, Index variable, basis::Status side) noexcept;
    void correct(Index variable) noexcept;
    void judge(Index variable, Real wrong) noexcept;
    void flip(const Bounds &bounds, std::span<const Index> flipped, const Solves &solves);

    Run &run_;
    Costs costs_;
    State state_;
    Sides sides_;
    Infeasibility dual_;
};

}
