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
#include "solver/nlp/enclosures.hpp"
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
    Index rows = 0;
};

struct Estimate
{
    Real value;
    bool proved;
    Dropped dropped;
};

struct Spread
{
    Real least;
    Real middle;
    Real most;
};

struct Refutation
{
    Real support;
    std::span<const Real> rows;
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
    Real value = 0.0;
    Index open = 0;
};

bool infeasible(Real support) noexcept;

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
    std::optional<Refutation> refutation(const Node &node, Timing timing);
    std::optional<Openings> openings(const Node &node,
                                     Real objective,
                                     std::span<const Opening> held,
                                     Timing timing);

  private:
    struct Split
    {
        Weights kept;
        std::optional<Enclosed> rest;
    };

    void place(const Node &node);
    bool fits(std::size_t row, Real y) const noexcept;
    bool proves(std::size_t row, Real y) const noexcept;
    Index unproved(std::span<const Real> rows) const noexcept;
    Real side(std::size_t row, Real y) const noexcept;
    bool mixed() const noexcept;
    bool priced() const noexcept;
    bool partial(std::span<const Real> rows) const noexcept;
    Estimate least(std::span<const Real> rows);
    bool stationary(Real residual, std::span<const Real> rows);
    Split shares_of(const Weights &weights);
    Real lagrangian(const Split &split, Products &charge);
    Estimate dual(const Weights &weights);
    std::optional<Refutation> refuted(std::span<const Real> rows);

    Problem &problem_;
    Magnitude magnitude_;
    Tolerances tolerances_;
    Proved proved_;
    Region region_;
    Records sides_;
    Records box_;
    Lagrangian lagrangian_;
    std::vector<Real> x_;
    std::optional<Enclosures> enclosures_;
    std::vector<Part> parts_;
    std::vector<Real> multipliers_;
    std::vector<Real> covered_;
    std::vector<Real> kept_;
    std::vector<Real> none_;
    std::vector<Real> values_;
    std::vector<Products> slopes_;
    std::vector<Spread> spreads_;
};

}
