#pragma once

#include "core/bricks/brick.hpp"
#include "core/numbers.hpp"
#include "core/options/options.hpp"
#include "core/timing/deadline.hpp"
#include "core/timing/timer.hpp"
#include "linalg/dense/inertia.hpp"
#include "linalg/dense/tile.hpp"
#include "linalg/sparse/block.hpp"
#include "linalg/sparse/pattern.hpp"
#include "linalg/symbolic/statistics.hpp"

#include <cstdint>
#include <span>
#include <string_view>
#include <vector>

namespace biyos::linalg
{

enum class Part
{
    All,
    Lower,
    Diagonal,
    Upper,
    DiagonalUpper,
};

struct Hints
{
    std::span<const std::int8_t> signs{};
    std::span<const Index> pairs{};
    std::span<const Index> order{};
    std::span<const Real> scale{};
    bool refined = false;
};

enum class Target
{
    Factored,
    Other,
};

struct Side
{
    std::span<const Index> rows;
    std::span<const Real> values;
};

struct Report
{
    enum class Claim
    {
        Exact,
        Perturbed,
        None,
    };

    Inertia inertia;
    Index perturbed;
    Index delayed;
    Index rank;
    std::vector<Index> zeros;
    symbolic::Statistics statistics;
    Claim claim;
};

class LinearSolver : public Brick
{
  public:
    static constexpr std::string_view kRole = "factor";
    static constexpr Option kOption = Option::LinalgFactor;
    static constexpr Index kPanel = 32;

    struct Capabilities
    {
        bool inertia;
        bool certified = false;
        bool threads;
        bool reentrant;
        bool repeatable;
        bool invariant;
        bool quasidefinite;
        bool inexact;
        bool parallel_solve;
        bool sparse_side;
        bool schur;
        bool bordering;
        bool rank_update;
        bool partial_refactor;
        bool null_basis;
        bool mixed_precision;
        bool gpu;
        bool out_of_core;
        bool low_rank;
        bool partial;
    };

    virtual Capabilities capabilities() const noexcept = 0;

    const Report &analyse(const Pattern &pattern, const Hints &hints, Timing timing);
    const Report &factor(std::span<const Real> values,
                         Timing timing,
                         const Deadline *deadline = nullptr);
    void solve(Part part, Block &block, Timing timing);
    void solve_sparse(const Side &side,
                      std::span<const Index> wanted,
                      std::span<Real> solution,
                      Timing timing);
    bool improve();
    void aim(Target target) noexcept;
    virtual void remember() noexcept {}
    virtual void recall() noexcept {}

  protected:
    Target target() const noexcept;

  private:
    virtual void do_analyse(const Pattern &pattern,
                            const Hints &hints,
                            Report &report,
                            Timing timing) = 0;
    virtual void do_factor(std::span<const Real> values,
                           Report &report,
                           Timing timing,
                           const Deadline *deadline) = 0;
    virtual void do_solve(Part part, Tile<Real> panel, Timing timing) = 0;
    virtual void do_sparse(const Side &side,
                           std::span<const Index> wanted,
                           std::span<Real> solution,
                           Timing timing);
    virtual bool do_improve() = 0;

    void check_factored(std::string_view operation) const;

    Index size_ = 0;
    Offset entries_ = 0;
    bool analysed_ = false;
    bool factored_ = false;
    Target target_ = Target::Factored;
    Report report_{};
};

void settle(Report &report, Index size, bool inertia);

}
