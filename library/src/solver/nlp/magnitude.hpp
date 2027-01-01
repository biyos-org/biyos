#pragma once

#include "core/numbers.hpp"
#include "core/numeric/exact.hpp"
#include "model/model.hpp"
#include "solver/nlp/build/problem.hpp"
#include "solver/nlp/lagrangian.hpp"

#include <cstddef>
#include <optional>
#include <span>
#include <vector>

namespace biyos::solver::nlp
{

struct Products
{
    Real magnitude = 0.0;
    Real factors = 0.0;
    Offset terms = 0;

    void add(Real product, Real factor = 0.0) noexcept;
    Real error() const noexcept;
};

class Magnitude
{
  public:
    Magnitude(const Model &model, const Functions &functions);

    bool covers(std::size_t row) const noexcept;
    bool covers(const Weights &weights) const noexcept;
    Products of(std::size_t row, std::span<const Real> x) const noexcept;
    std::optional<Real> exact(std::size_t row, std::span<const Real> x, ExactSum &sum) const;
    Products of(const Weights &weights,
                std::span<const Real> x,
                std::span<Products> slopes) const noexcept;

  private:
    struct Sums
    {
        Products value;
        std::span<Products> slopes;
    };

    bool covers(Index function, Real weight) const noexcept;
    void add(Sums &sums, Index function, Real weight, std::span<const Real> x) const noexcept;
    void add_value(Products &value,
                   Index function,
                   Real weight,
                   std::span<const Real> x) const noexcept;
    void add_slopes(std::span<Products> slopes,
                    Index function,
                    Real weight,
                    std::span<const Real> x) const noexcept;

    const Model &model_;
    std::optional<Index> objective_;
    std::span<const Index> rows_;
    std::vector<bool> quadratic_;
};

}
