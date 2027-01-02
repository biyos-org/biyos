#pragma once

#include "core/bricks/registry.hpp"
#include "core/numbers.hpp"
#include "core/numeric/tolerances.hpp"
#include "core/options/lookup.hpp"
#include "core/timing/deadline.hpp"
#include "core/timing/timer.hpp"
#include "ipm/engine.hpp"
#include "ipm/form/form.hpp"
#include "ipm/form/problem.hpp"
#include "model/model.hpp"
#include "relax/convexity.hpp"
#include "solver/method.hpp"
#include "solver/nlp/bound.hpp"
#include "solver/nlp/referee.hpp"
#include "solver/ranges.hpp"
#include "solver/result.hpp"
#include "solver/root.hpp"
#include "solver/search/boxed.hpp"
#include "solver/search/lattice.hpp"
#include "tree/domain.hpp"
#include "tree/search.hpp"

#include <optional>
#include <span>
#include <vector>

namespace biyos::solver::search
{

struct Proofs
{
    bool objective;
    std::vector<relax::Sides> rows;
};

struct NodeResult
{
    tree::Evaluation evaluation;
    std::optional<std::span<const Real>> point;
    Real objective;
    bool converged;
    Index iterations;
};

Proofs proofs_of(const Model &model,
                 const Registry &registry,
                 const Lookup &lookup,
                 Timing timing,
                 const Deadline &deadline);

class NodeSolve
{
  public:
    NodeSolve(Root root, Method method, Proofs proofs, Timing timing);
    NodeSolve(const NodeSolve &) = delete;
    NodeSolve &operator=(const NodeSolve &) = delete;
    NodeSolve(NodeSolve &&) = delete;
    NodeSolve &operator=(NodeSolve &&) = delete;

    const Model &model() const noexcept;
    std::optional<tree::Box> box() const;
    NodeResult solve(const tree::Box &box, const Deadline &deadline, Timing timing);
    bool fix(std::span<const Real> lower,
             std::span<const Real> upper,
             const Deadline &deadline,
             Timing timing);
    std::optional<tree::Candidate> round();
    Real exact(Timing timing);
    const Point &settled() const noexcept;
    Real sense() const;

  private:
    struct Run
    {
        Run(NodeSolve &solve, Timing timing);

        Boxed forward;
        Boxed back;
        ipm::Form form;
        nlp::Referee referee;
        const Point *point = nullptr;
    };

    class Judge final : public ipm::Exit
    {
      public:
        Judge(NodeSolve &solve, nlp::Referee &referee, Timing timing);

        ipm::Ruling judge(const ipm::Iterate &iterate) override;
        bool refutes(const ipm::Iterate &iterate) override;
        std::optional<Real> share(const ipm::Iterate &point) override;

      private:
        NodeSolve &solve_;
        nlp::Referee &referee_;
        Timing timing_;
    };

    struct Held
    {
        std::vector<Real> lower;
        std::vector<Real> upper;
        std::span<const Band> own;

        ipm::Bounds view() const noexcept;
    };

    nlp::Bound bound_over(nlp::Region region);
    nlp::Referee referee_of(const ipm::Form &form, Boxed &back, Timing timing);
    ipm::Outcome solved(std::span<const Real> lower,
                        std::span<const Real> upper,
                        const Deadline &deadline,
                        Timing timing);
    void map(std::span<const Real> lower, std::span<const Real> upper);
    tree::Evaluation judged(const Point &point,
                            Real guess,
                            TerminationStatus status,
                            Timing timing);
    Real raised(const nlp::Estimate &proved) const;

    Root root_;
    Method method_;
    Proofs proofs_;
    Tolerances tolerances_;
    nlp::Policies policies_;
    nlp::Bound bound_;
    nlp::Bound exact_;
    std::optional<Lattice> lattice_;
    Ranges ranges_;
    Held whole_;
    std::optional<tree::Box> user_;
    Held forward_;
    Held back_;
    std::vector<Real> x_;
    Point point_;
    Point settled_;
    std::optional<Run> run_;
};

}
