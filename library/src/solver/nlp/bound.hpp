#pragma once

#include "core/numbers.hpp"
#include "core/numeric/tolerances.hpp"
#include "core/options/lookup.hpp"
#include "core/timing/timer.hpp"
#include "ipm/form/problem.hpp"
#include "linalg/sparse/columns.hpp"
#include "model/model.hpp"
#include "relax/prover.hpp"
#include "solver/nlp/build/problem.hpp"
#include "solver/nlp/lagrangian.hpp"
#include "solver/nlp/magnitude.hpp"

#include <optional>
#include <span>
#include <vector>

namespace biyos::solver::nlp
{

enum class Region
{
    Accepted,
    Exact,
};

struct Proved
{
    bool objective;
    std::span<const relax::Sides> rows;
};

struct Dropped
{
    Real residual = 0.0;
    Index columns = 0;
};

struct Estimate
{
    Real value;
    bool proved;
    Dropped dropped;
};

struct Opening
{
    Index column;
    Real excess;
};

struct Openings
{
    std::span<const Real> rows;
    const linalg::Columns &pattern;
    std::span<const Real> jacobian;
    std::vector<Opening> columns;
};

class Bound
{
  public:
    struct Node
    {
        ipm::Bounds box;
        std::span<const Real> x;
        std::span<const Real> rows;
    };

    Bound(Problem &problem, const Model &model, const Lookup &lookup, Proved proved, Region region);

    Estimate estimate(const Node &node, Timing timing);
    bool infeasible(const Node &node, Timing timing);
    std::optional<Openings> openings(const Node &node, Timing timing);

  private:
    void place(const Node &node);
    bool fits(std::size_t row, Real y) const noexcept;
    void restore(std::span<const Real> rows) noexcept;
    Real side(std::size_t row) const noexcept;
    bool provable() const noexcept;
    bool partial(std::span<const Real> rows) const noexcept;
    Estimate least(std::span<const Real> rows);
    bool stationary(Real residual, std::span<const Real> rows);
    Real lagrangian(const Weights &weights, Products &charge);
    Estimate dual(const Weights &weights);

    Problem &problem_;
    Magnitude magnitude_;
    Tolerances tolerances_;
    Proved proved_;
    Region region_;
    Records sides_;
    Records box_;
    Lagrangian lagrangian_;
    std::vector<Real> x_;
    std::vector<Real> multipliers_;
    std::vector<Real> none_;
    std::vector<Real> values_;
    std::vector<Products> slopes_;
};

}
