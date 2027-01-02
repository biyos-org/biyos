#include "chain.hpp"
#include "core/bricks/registry.hpp"
#include "core/env/env.hpp"
#include "core/env/error.hpp"
#include "core/env/status.hpp"
#include "core/events/event.hpp"
#include "core/numbers.hpp"
#include "core/numeric/limits.hpp"
#include "core/numeric/tolerances.hpp"
#include "core/options/lookup.hpp"
#include "core/options/options.hpp"
#include "core/stopping/stopping.hpp"
#include "core/text/text.hpp"
#include "core/timing/deadline.hpp"
#include "core/timing/interrupt.hpp"
#include "core/timing/timer.hpp"
#include "counting.hpp"
#include "failure.hpp"
#include "ipm/barrier/barrier.hpp"
#include "ipm/barrier/monotone.hpp"
#include "ipm/block/blocks.hpp"
#include "ipm/block/orthant.hpp"
#include "ipm/correct/correct.hpp"
#include "ipm/correct/fixed.hpp"
#include "ipm/correct/inertia.hpp"
#include "ipm/engine.hpp"
#include "ipm/form/form.hpp"
#include "ipm/form/iterate.hpp"
#include "ipm/form/problem.hpp"
#include "ipm/form/relaxation.hpp"
#include "ipm/globalize/globalize.hpp"
#include "ipm/kkt/kkt.hpp"
#include "ipm/solve.hpp"
#include "ipm/step/boundary.hpp"
#include "ipm/step/step.hpp"
#include "ipm/utils/nonfinite.hpp"
#include "linalg/dense/inertia.hpp"
#include "linalg/dense/tile.hpp"
#include "linalg/factor/factor.hpp"
#include "linalg/refine/refine.hpp"
#include "linalg/residual/backward.hpp"
#include "linalg/residual/inverse.hpp"
#include "linalg/residual/operator.hpp"
#include "linalg/residual/residual.hpp"
#include "linalg/sparse/columns.hpp"
#include "linalg/sparse/pattern.hpp"
#include "linalg/vector/norm.hpp"
#include "problems.hpp"
#include "quadratic.hpp"
#include "solver/bricks.hpp"
#include "sparse.hpp"
#include "standing.hpp"
#include "wrapped.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <limits>
#include <memory>
#include <numeric>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace
{

using biyos::Band;
using biyos::Claim;
using biyos::Deadline;
using biyos::Env;
using biyos::Error;
using biyos::ErrorKind;
using biyos::Event;
using biyos::EventKind;
using biyos::EventLevel;
using biyos::Factory;
using biyos::Index;
using biyos::Interrupt;
using biyos::kEpsilon;
using biyos::kInfinity;
using biyos::Lookup;
using biyos::Option;
using biyos::Options;
using biyos::Real;
using biyos::Registry;
using biyos::Stopping;
using biyos::TerminationStatus;
using biyos::text_of;
using biyos::Timing;
using biyos::TimingTree;
using biyos::to_size;
using biyos::Tolerances;
using biyos::ipm::Accepted;
using biyos::ipm::all_finite;
using biyos::ipm::Barrier;
using biyos::ipm::Blocks;
using biyos::ipm::Boundary;
using biyos::ipm::Bounds;
using biyos::ipm::Correction;
using biyos::ipm::Delta;
using biyos::ipm::Duals;
using biyos::ipm::Engine;
using biyos::ipm::Exit;
using biyos::ipm::Fixed;
using biyos::ipm::Form;
using biyos::ipm::Globalization;
using biyos::ipm::Inertial;
using biyos::ipm::Iterate;
using biyos::ipm::Lengths;
using biyos::ipm::Monotone;
using biyos::ipm::MultiplierStarts;
using biyos::ipm::Outcome;
using biyos::ipm::Probe;
using biyos::ipm::Problem;
using biyos::ipm::Proof;
using biyos::ipm::Resumed;
using biyos::ipm::roles_of;
using biyos::ipm::Ruling;
using biyos::ipm::Setup;
using biyos::ipm::Shape;
using biyos::ipm::Standing;
using biyos::ipm::Subproblem;
using biyos::ipm::Trial;
using biyos::linalg::Columns;
using biyos::linalg::Inertia;
using biyos::linalg::infinity_norm;
using biyos::linalg::Inverse;
using biyos::linalg::LinearSolver;
using biyos::linalg::Operator;
using biyos::linalg::Part;
using biyos::linalg::Pattern;
using biyos::linalg::Refinement;
using biyos::linalg::Refining;
using biyos::linalg::Report;
using biyos::linalg::Residual;
using biyos::linalg::Tile;
using biyos::stopping::Check;
using biyos::stopping::check_of;
using biyos::stopping::error_of;
using biyos::stopping::kComplementarity;
using biyos::stopping::kFeasibility;
using biyos::stopping::kStationarity;
using biyos::stopping::Measures;
using biyos::stopping::Misses;
using biyos::stopping::slots_of;
using biyos::stopping::threshold_of;
using biyos::stopping::Verdict;
using biyos::test::below;
using biyos::test::between;
using biyos::test::Bound;
using biyos::test::boxed;
using biyos::test::Chain;
using biyos::test::circle;
using biyos::test::clash;
using biyos::test::concave;
using biyos::test::Counting;
using biyos::test::covered;
using biyos::test::dependent;
using biyos::test::duplicated;
using biyos::test::equality;
using biyos::test::expect_same;
using biyos::test::failure;
using biyos::test::flat;
using biyos::test::inconsistent;
using biyos::test::inequality;
using biyos::test::inexact;
using biyos::test::kConcave;
using biyos::test::kTall;
using biyos::test::kTop;
using biyos::test::linear;
using biyos::test::loose;
using biyos::test::merged;
using biyos::test::opposed;
using biyos::test::outside;
using biyos::test::pinned;
using biyos::test::Quadratic;
using biyos::test::ray;
using biyos::test::repeated;
using biyos::test::rowless;
using biyos::test::saddle;
using biyos::test::sloped;
using biyos::test::Sparse;
using biyos::test::tables;
using biyos::test::thin;
using biyos::test::unit_circle;
using biyos::test::unused;
using biyos::test::Wrapped;

using Reals = std::vector<Real>;
using Bits = std::vector<std::uint64_t>;
using Events = std::vector<Event>;

constexpr Real kNear = 1e-6;
constexpr Real kBackward = 1e-6;
constexpr Real kStalled = 0.25;
constexpr Real kSpacing = 0x1p-10;
constexpr Real kNan = std::numeric_limits<Real>::quiet_NaN();
constexpr Real kHuge = 1.5e308;
constexpr Index kLinks = 400;
constexpr Real kLinkStart = 3.0;
constexpr Index kStrengthened = 2;
constexpr Real kSteep = 1e6;
constexpr Real kStrict = 1e-6;
constexpr Real kLenient = 1.0;
constexpr Real kTight = 1e-9;
constexpr Real kRaised = 1e-2;
constexpr Real kMissed = 5e-7;
constexpr Real kShare = 1e-2;
constexpr Real kLarge = 10.0;
constexpr std::size_t kMoves = 200;
constexpr std::string_view kMoved = "the bounds at the point move within the feasibility tolerance";
constexpr std::string_view kBack =
    "the bounds the point crosses move back within the gap tolerance";
constexpr std::string_view kRested = "the last steps prove no progress";
constexpr std::string_view kRefused = "the line search found no acceptable step";
constexpr Index kAlways = 100;
constexpr std::string_view kSingular =
    "the KKT matrix is singular, so its constraint block is shifted";

enum class Fault
{
    None,
    Objective,
    Gradient,
    Row,
    Jacobian,
    Hessian,
    Throw,
};

class Exponential final : public Problem
{
  public:
    explicit Exponential(Fault fault) : fault_(fault) {}

    Shape shape() const override { return {.variables = 2, .rows = 2}; }
    Bounds variable_bounds() const override { return {lower_, upper_, own_}; }
    Bounds row_bounds() const override { return {row_lower_, row_upper_, own_}; }
    MultiplierStarts multiplier_starts() const override { return {}; }
    const Columns &jacobian_pattern() const override { return jacobian_; }
    const Pattern &hessian_pattern() const override { return hessian_; }

    Real objective(std::span<const Real> x) override;
    void gradient(std::span<const Real> x, std::span<Real> g) override;
    void rows(std::span<const Real> x, std::span<Real> values) override;
    void jacobian(std::span<const Real> x, std::span<Real> values) override;
    void hessian(std::span<const Real> x,
                 Real weight,
                 std::span<const Real> weights,
                 std::span<Real> values) override;

  private:
    Real poisoned(Fault fault, Real value) const { return fault_ == fault ? kNan : value; }

    Fault fault_;
    Reals lower_{-kInfinity, -kInfinity};
    Reals upper_{kInfinity, 10.0};
    Reals row_lower_{1.0, -kInfinity};
    Reals row_upper_{kInfinity, 3.0};
    std::vector<Band> own_{{}, {}};
    Columns jacobian_{2, {0, 2, 4}, {0, 1, 0, 1}};
    Pattern hessian_{2, {0, 1, 2}, {0, 1}};
};

Real Exponential::objective(std::span<const Real> x)
{
    if (fault_ == Fault::Throw)
    {
        throw Error(ErrorKind::Callback, "objective", "failed");
    }
    return poisoned(Fault::Objective, std::exp(x[0]) + std::exp(x[1]));
}

void Exponential::gradient(std::span<const Real> x, std::span<Real> g)
{
    g[0] = std::exp(x[0]);
    g[1] = poisoned(Fault::Gradient, std::exp(x[1]));
}

void Exponential::rows(std::span<const Real> x, std::span<Real> values)
{
    values[0] = x[0] + x[1];
    values[1] = poisoned(Fault::Row, x[0] - x[1]);
}

void Exponential::jacobian(std::span<const Real>, std::span<Real> values)
{
    values[0] = 1.0;
    values[1] = 1.0;
    values[2] = 1.0;
    values[3] = poisoned(Fault::Jacobian, -1.0);
}

void Exponential::hessian(std::span<const Real> x,
                          Real weight,
                          std::span<const Real>,
                          std::span<Real> values)
{
    values[0] = poisoned(Fault::Hessian, weight * std::exp(x[0]));
    values[1] = weight * std::exp(x[1]);
}

class Hyperbolic final : public Problem
{
  public:
    Shape shape() const override { return {.variables = 2, .rows = 1}; }
    Bounds variable_bounds() const override { return {lower_, upper_, own_}; }
    Bounds row_bounds() const override { return {zero_, zero_, row_}; }
    MultiplierStarts multiplier_starts() const override { return {}; }
    const Columns &jacobian_pattern() const override { return jacobian_; }
    const Pattern &hessian_pattern() const override { return hessian_; }

    Real objective(std::span<const Real> x) override;
    void gradient(std::span<const Real> x, std::span<Real> g) override;
    void rows(std::span<const Real> x, std::span<Real> values) override;
    void jacobian(std::span<const Real> x, std::span<Real> values) override;
    void hessian(std::span<const Real> x,
                 Real weight,
                 std::span<const Real> weights,
                 std::span<Real> values) override;

  private:
    Reals lower_{-kInfinity, -kInfinity};
    Reals upper_{kInfinity, kInfinity};
    Reals zero_{0.0};
    std::vector<Band> own_{{}, {}};
    std::vector<Band> row_{{}};
    Columns jacobian_{1, {0, 1, 2}, {0, 0}};
    Pattern hessian_{2, {0, 1, 2}, {0, 1}};
};

Real Hyperbolic::objective(std::span<const Real> x)
{
    return std::hypot(1.0, x[0]) + std::hypot(1.0, x[1]);
}

void Hyperbolic::gradient(std::span<const Real> x, std::span<Real> g)
{
    g[0] = x[0] / std::hypot(1.0, x[0]);
    g[1] = x[1] / std::hypot(1.0, x[1]);
}

void Hyperbolic::rows(std::span<const Real> x, std::span<Real> values)
{
    values[0] = x[0] - x[1];
}

void Hyperbolic::jacobian(std::span<const Real>, std::span<Real> values)
{
    values[0] = 1.0;
    values[1] = -1.0;
}

void Hyperbolic::hessian(std::span<const Real> x,
                         Real weight,
                         std::span<const Real>,
                         std::span<Real> values)
{
    values[0] = weight / std::pow(std::hypot(1.0, x[0]), 3);
    values[1] = weight / std::pow(std::hypot(1.0, x[1]), 3);
}

class Steep final : public Problem
{
  public:
    static constexpr Real kEdge = 5.0;

    Shape shape() const override { return {.variables = 1, .rows = 0}; }
    Bounds variable_bounds() const override { return {lower_, upper_, own_}; }
    Bounds row_bounds() const override { return {{}, {}, {}}; }
    MultiplierStarts multiplier_starts() const override { return {}; }
    const Columns &jacobian_pattern() const override { return jacobian_; }
    const Pattern &hessian_pattern() const override { return hessian_; }

    Real objective(std::span<const Real> x) override
    {
        return x[0] > kEdge ? kInfinity : std::exp(x[0]) - 2.0 * x[0];
    }
    void gradient(std::span<const Real> x, std::span<Real> g) override
    {
        g[0] = std::exp(x[0]) - 2.0;
    }
    void rows(std::span<const Real>, std::span<Real>) override {}
    void jacobian(std::span<const Real>, std::span<Real>) override {}
    void hessian(std::span<const Real> x,
                 Real weight,
                 std::span<const Real>,
                 std::span<Real> values) override
    {
        values[0] = weight * std::exp(x[0]);
    }

  private:
    Reals lower_{-kInfinity};
    Reals upper_{kInfinity};
    std::vector<Band> own_{{}};
    Columns jacobian_{0, {0, 0}, {}};
    Pattern hessian_{1, {0, 1}, {0}};
};

class Sextic final : public Problem
{
  public:
    static constexpr Real kQuartic = -1.0 / 2.3;
    static constexpr Real kSextic = 0.3 * kQuartic;

    Shape shape() const override { return {.variables = 1, .rows = 0}; }
    Bounds variable_bounds() const override { return {lower_, upper_, own_}; }
    Bounds row_bounds() const override { return {{}, {}, {}}; }
    MultiplierStarts multiplier_starts() const override { return {}; }
    const Columns &jacobian_pattern() const override { return jacobian_; }
    const Pattern &hessian_pattern() const override { return hessian_; }

    Real objective(std::span<const Real> x) override
    {
        const Real t = x[0] + 1.0;
        return 0.5 * t * t + kQuartic / 4.0 * std::pow(t, 4) - kSextic / 6.0 * std::pow(t, 6);
    }
    void gradient(std::span<const Real> x, std::span<Real> g) override
    {
        const Real t = x[0] + 1.0;
        g[0] = t + kQuartic * std::pow(t, 3) - kSextic * std::pow(t, 5);
    }
    void rows(std::span<const Real>, std::span<Real>) override {}
    void jacobian(std::span<const Real>, std::span<Real>) override {}
    void hessian(std::span<const Real> x,
                 Real weight,
                 std::span<const Real>,
                 std::span<Real> values) override
    {
        const Real t = x[0] + 1.0;
        values[0] = weight * (1.0 + 3.0 * kQuartic * t * t - 5.0 * kSextic * std::pow(t, 4));
    }

  private:
    Reals lower_{-kInfinity};
    Reals upper_{kInfinity};
    std::vector<Band> own_{{}};
    Columns jacobian_{0, {0, 0}, {}};
    Pattern hessian_{1, {0, 1}, {0}};
};

class Flat final : public Problem
{
  public:
    Shape shape() const override { return {.variables = 1, .rows = 0}; }
    Bounds variable_bounds() const override { return {lower_, upper_, own_}; }
    Bounds row_bounds() const override { return {{}, {}, {}}; }
    MultiplierStarts multiplier_starts() const override { return {}; }
    const Columns &jacobian_pattern() const override { return jacobian_; }
    const Pattern &hessian_pattern() const override { return hessian_; }

    Real objective(std::span<const Real>) override { return kInfinity; }
    void gradient(std::span<const Real>, std::span<Real> g) override { g[0] = 0.0; }
    void rows(std::span<const Real>, std::span<Real>) override {}
    void jacobian(std::span<const Real>, std::span<Real>) override {}
    void hessian(std::span<const Real>,
                 Real weight,
                 std::span<const Real>,
                 std::span<Real> values) override
    {
        values[0] = weight;
    }

  private:
    Reals lower_{-kInfinity};
    Reals upper_{kInfinity};
    std::vector<Band> own_{{}};
    Columns jacobian_{0, {0, 0}, {}};
    Pattern hessian_{1, {0, 1}, {0}};
};

struct Trace
{
    Reals u;
    Reals w;
    Real stationarity = 0.0;
    Real primal = 0.0;
    Real scale = 0.0;
    Real threshold = 0.0;
    Real error = 0.0;
};

using Traces = std::vector<Trace>;

class Sliding final : public Quadratic
{
  public:
    Sliding() : Quadratic({.linear = {0.0}, .quadratic = {1.0}}, kVariables, {}) {}

    Real objective(std::span<const Real> x) override
    {
        return Quadratic::objective(x) - center_ * x[0];
    }
    void gradient(std::span<const Real> x, std::span<Real> g) override
    {
        Quadratic::gradient(x, g);
        g[0] -= center_;
    }
    bool weighted() const override { return true; }
    bool reweight(const Standing &, std::span<const Real>) override
    {
        return std::exchange(center_, kCenter) < kCenter;
    }

    static constexpr Real kCenter = 1.0;

  private:
    static constexpr std::array kVariables{Bound{.lower = -kInfinity, .upper = kInfinity}};

    Real center_ = 0.0;
};

class Weighted final : public Problem
{
  public:
    explicit Weighted(Problem &inner) : inner_(inner) {}

    Shape shape() const override { return inner_.shape(); }
    Bounds variable_bounds() const override { return inner_.variable_bounds(); }
    Bounds row_bounds() const override { return inner_.row_bounds(); }
    MultiplierStarts multiplier_starts() const override { return inner_.multiplier_starts(); }
    const Columns &jacobian_pattern() const override { return inner_.jacobian_pattern(); }
    const Pattern &hessian_pattern() const override { return inner_.hessian_pattern(); }

    Real objective(std::span<const Real> x) override { return inner_.objective(x); }
    void gradient(std::span<const Real> x, std::span<Real> g) override
    {
        fresh_ = true;
        ++gradients;
        inner_.gradient(x, g);
    }
    void rows(std::span<const Real> x, std::span<Real> values) override { inner_.rows(x, values); }
    void jacobian(std::span<const Real> x, std::span<Real> values) override
    {
        inner_.jacobian(x, values);
    }
    void hessian(std::span<const Real> x,
                 Real weight,
                 std::span<const Real> weights,
                 std::span<Real> values) override
    {
        stale += fresh_ ? 0 : 1;
        inner_.hessian(x, weight, weights, values);
    }
    bool weighted() const override { return active; }
    bool reweight(const Standing &standing, std::span<const Real> x) override
    {
        fresh_ = false;
        slopes.assign(standing.slopes.begin(), standing.slopes.end());
        standings.push_back(standing);
        standings.back().slopes = {};
        point.assign(x.begin(), x.end());
        return changes;
    }

    std::vector<Standing> standings;
    bool active = true;
    bool changes = true;
    Reals slopes;
    Reals point;
    Index stale = 0;
    Index gradients = 0;

  private:
    Problem &inner_;
    bool fresh_ = true;
};

class Recorded final : public Barrier
{
  public:
    explicit Recorded(Traces &traces) : traces_(traces) {}

    Real start() const noexcept override { return Monotone::kStart; }

  private:
    Real do_update(Real mu, const Subproblem &subproblem, Probe &) noexcept override;

    Traces &traces_;
};

Real Recorded::do_update(Real mu, const Subproblem &subproblem, Probe &) noexcept
{
    traces_.push_back({.u = Reals(subproblem.u.begin(), subproblem.u.end()),
                       .w = Reals(subproblem.w.begin(), subproblem.w.end()),
                       .stationarity = subproblem.stationarity,
                       .primal = subproblem.primal,
                       .scale = subproblem.scale,
                       .threshold = subproblem.threshold,
                       .error = subproblem.error});
    return mu;
}

struct Watch
{
    bool update = false;
    bool accepted = false;
    Index clears = 0;
    Index resets = 0;
    Index probes = 0;
    bool corrections = false;
    Real backward = 0.0;
    Reals slopes = {};
    Index rests = 0;
    bool silent = false;
    Index lowerings = 0;
};

class Shifting final : public Barrier
{
  public:
    explicit Shifting(Watch &watch) : watch_(watch) {}

    Real start() const noexcept override { return Monotone::kStart; }

  private:
    Real do_update(Real mu, const Subproblem &, Probe &probe) override
    {
        watch_.probes += all_finite(probe.direction(0.5 * mu)) ? 1 : 0;
        return watch_.update ? 0.5 * mu : mu;
    }
    Real do_rested(Real mu, const Subproblem &) noexcept override
    {
        if (watch_.lowerings == 0)
        {
            return mu;
        }
        --watch_.lowerings;
        return 0.5 * mu;
    }
    Real do_accepted(Real mu) noexcept override { return watch_.accepted ? 0.5 * mu : mu; }
    void do_reset() noexcept override { ++watch_.clears; }

    Watch &watch_;
};

class Retry final : public Correction
{
  public:
    static constexpr Real kShift = 3.0;

    explicit Retry(std::optional<Delta> stronger) : stronger_(stronger) {}

    Delta first(Real, Real) noexcept override { return {}; }
    std::optional<Delta> retry(const Report &, const Inertia &, Real) noexcept override;
    std::optional<Delta> stronger(Real) noexcept override { return stronger_; }
    Delta retained(Delta) const noexcept override { return {}; }

  private:
    std::optional<Delta> stronger_;
    bool retried_ = false;
};

std::optional<Delta> Retry::retry(const Report &, const Inertia &, Real) noexcept
{
    if (retried_)
    {
        return std::nullopt;
    }
    retried_ = true;
    return Delta{.w = kShift, .c = 0.0};
}

class Infinite final : public Correction
{
  public:
    Delta first(Real, Real) noexcept override { return {.w = kInfinity, .c = 0.0}; }
    std::optional<Delta> retry(const Report &, const Inertia &, Real) noexcept override
    {
        return std::nullopt;
    }
    std::optional<Delta> stronger(Real) noexcept override { return std::nullopt; }
    Delta retained(Delta) const noexcept override { return {}; }
};

class Blind final : public Wrapped
{
  public:
    using Wrapped::Wrapped;

    Capabilities capabilities() const noexcept override { return {}; }
};

class Hiding final : public Wrapped
{
  public:
    using Wrapped::Wrapped;

  private:
    void do_factor(std::span<const Real> values,
                   Report &report,
                   Timing timing,
                   const Deadline *deadline) override
    {
        Wrapped::do_factor(values, report, timing, deadline);
        if (report.zeros.empty())
        {
            return;
        }
        hide_ = !hide_;
        if (hide_)
        {
            report.inertia.positive += report.inertia.zero;
            report.inertia.zero = 0;
            report.rank = report.inertia.rank();
            report.zeros.clear();
        }
    }

    bool hide_ = false;
};

class Halting final : public Wrapped
{
  public:
    Halting(std::unique_ptr<LinearSolver> inner, Interrupt &interrupt)
        : Wrapped(std::move(inner)), interrupt_(interrupt)
    {
    }

  private:
    void do_factor(std::span<const Real> values,
                   Report &report,
                   Timing timing,
                   const Deadline *deadline) override
    {
        Wrapped::do_factor(values, report, timing, deadline);
        if (++factors_ == kStrengthened)
        {
            interrupt_.request();
            report.claim = Report::Claim::None;
        }
    }

    Interrupt &interrupt_;
    Index factors_ = 0;
};

class Spoiling final : public Wrapped
{
  public:
    using Wrapped::Wrapped;

  private:
    void do_factor(std::span<const Real> values,
                   Report &report,
                   Timing timing,
                   const Deadline *deadline) override
    {
        Wrapped::do_factor(values, report, timing, deadline);
        spoiled_ = ++factors_ >= kStrengthened;
    }
    void do_solve(Part part, Tile<Real> panel, Timing timing) override
    {
        Wrapped::do_solve(part, panel, timing);
        if (spoiled_)
        {
            panel.at(0, 0) = kNan;
        }
    }

    Index factors_ = 0;
    bool spoiled_ = false;
};

class Counted final : public Globalization
{
  public:
    static constexpr Index kTrials = 3;

  private:
    void do_prepare(const Setup &) override {}
    std::optional<Accepted> do_accept(Trial &, Lengths lengths, Real) override
    {
        return Accepted{.lengths = lengths, .trials = kTrials};
    }
    void do_reset() noexcept override {}
};

class Refused final : public Globalization
{
  private:
    void do_prepare(const Setup &) override {}
    std::optional<Accepted> do_accept(Trial &, Lengths, Real) override { return std::nullopt; }
    void do_reset() noexcept override {}
};

class Middle final : public Globalization
{
  public:
    static constexpr Index kRefused = 2;

  private:
    void do_prepare(const Setup &) override {}
    std::optional<Accepted> do_accept(Trial &, Lengths lengths, Real) override
    {
        if (asked_++ != kRefused)
        {
            return std::nullopt;
        }
        return Accepted{.lengths = lengths};
    }
    void do_reset() noexcept override {}

    Index asked_ = 0;
};

class Hesitant final : public Globalization
{
  public:
    explicit Hesitant(Watch &watch) : watch_(watch) {}

  private:
    void do_prepare(const Setup &) override {}
    std::optional<Accepted> do_accept(Trial &trial, Lengths lengths, Real) override
    {
        watch_.slopes.push_back(trial.slope().objective);
        if (!std::exchange(refused_, true))
        {
            return std::nullopt;
        }
        return Accepted{.lengths = lengths};
    }
    void do_reset() noexcept override {}

    Watch &watch_;
    bool refused_ = false;
};

class Watched final : public Globalization
{
  public:
    explicit Watched(Watch &watch) : watch_(watch) {}

  private:
    void do_prepare(const Setup &setup) override { watch_.corrections = setup.corrections; }
    std::optional<Accepted> do_accept(Trial &, Lengths lengths, Real) override
    {
        return Accepted{.lengths = lengths};
    }
    void do_reset() noexcept override { ++watch_.resets; }

    Watch &watch_;
};

class Resting final : public Globalization
{
  public:
    explicit Resting(Watch &watch) : watch_(watch) {}

  private:
    void do_prepare(const Setup &) override {}
    std::optional<Accepted> do_accept(Trial &, Lengths lengths, Real) override
    {
        if (watch_.rests == 0)
        {
            return Accepted{.lengths = lengths, .silent = watch_.silent};
        }
        --watch_.rests;
        return Accepted{.lengths = {}, .silent = true};
    }
    void do_reset() noexcept override {}

    Watch &watch_;
};

class Poisoned final : public Refining
{
  private:
    void reserve(Index, Index) override {}
    Refinement do_refine(const Operator &,
                         const Inverse &,
                         std::span<const Real>,
                         std::span<Real> x,
                         const Settings &,
                         Residual &,
                         Timing) override
    {
        x[0] = kNan;
        return {.steps = 0, .backward = {}, .outcome = Refinement::Outcome::Converged};
    }
};

class Settling final : public Refining
{
  private:
    void reserve(Index, Index) override {}
    Refinement do_refine(const Operator &,
                         const Inverse &,
                         std::span<const Real>,
                         std::span<Real>,
                         const Settings &,
                         Residual &,
                         Timing) override
    {
        if (std::exchange(settled_, true))
        {
            return {.steps = 0, .backward = {}, .outcome = Refinement::Outcome::Converged};
        }
        return {.steps = 0,
                .backward = {.omega1 = 0.0, .omega2 = kStalled},
                .outcome = Refinement::Outcome::Stalled};
    }

    bool settled_ = false;
};

class Measured final : public Refining
{
  public:
    explicit Measured(Watch &watch) : watch_(watch) {}

  private:
    void reserve(Index, Index) override {}
    Refinement do_refine(const Operator &a,
                         const Inverse &,
                         std::span<const Real> b,
                         std::span<Real> x,
                         const Settings &,
                         Residual &residual,
                         Timing) override
    {
        const biyos::linalg::Backward backward = residual.measure(a, b, x);
        watch_.backward = (std::max)(watch_.backward, backward.worst());
        return {.steps = 0, .backward = backward, .outcome = Refinement::Outcome::Converged};
    }

    Watch &watch_;
};

Factory<Barrier> recorded(Traces &traces)
{
    return [&traces](const Lookup &) { return std::make_unique<Recorded>(traces); };
}

std::unique_ptr<LinearSolver> make_blind(const Registry &registry, const Lookup &lookup)
{
    return std::make_unique<Blind>(registry.make<LinearSolver>("lapack", lookup));
}

std::unique_ptr<LinearSolver> make_hiding(const Registry &registry, const Lookup &lookup)
{
    return std::make_unique<Hiding>(registry.make<LinearSolver>("lapack", lookup));
}

std::unique_ptr<LinearSolver> make_halting(const Registry &registry,
                                           Interrupt &interrupt,
                                           const Lookup &lookup)
{
    return std::make_unique<Halting>(registry.make<LinearSolver>("lapack", lookup), interrupt);
}

std::unique_ptr<LinearSolver> make_spoiling(const Registry &registry, const Lookup &lookup)
{
    return std::make_unique<Spoiling>(registry.make<LinearSolver>("lapack", lookup));
}

Factory<Barrier> shifting(Watch &watch)
{
    return [&watch](const Lookup &) { return std::make_unique<Shifting>(watch); };
}

Factory<Refining> measured(Watch &watch)
{
    return [&watch](const Lookup &) { return std::make_unique<Measured>(watch); };
}

Factory<Globalization> watched(Watch &watch)
{
    return [&watch](const Lookup &) { return std::make_unique<Watched>(watch); };
}

Factory<Globalization> resting(Watch &watch)
{
    return [&watch](const Lookup &) { return std::make_unique<Resting>(watch); };
}

std::unique_ptr<Correction> make_retry(const Lookup &)
{
    return std::make_unique<Retry>(std::nullopt);
}

std::unique_ptr<Correction> make_overflow(const Lookup &)
{
    return std::make_unique<Retry>(Delta{.w = kInfinity, .c = 0.0});
}

std::unique_ptr<Correction> make_infinite(const Lookup &)
{
    return std::make_unique<Infinite>();
}

std::unique_ptr<Globalization> make_counted(const Lookup &)
{
    return std::make_unique<Counted>();
}

std::unique_ptr<Globalization> make_refused(const Lookup &)
{
    return std::make_unique<Refused>();
}

std::unique_ptr<Globalization> make_middle(const Lookup &)
{
    return std::make_unique<Middle>();
}

Factory<Globalization> hesitant(Watch &watch)
{
    return [&watch](const Lookup &) { return std::make_unique<Hesitant>(watch); };
}

std::unique_ptr<Refining> make_poisoned(const Lookup &)
{
    return std::make_unique<Poisoned>();
}

std::unique_ptr<Refining> make_settling(const Lookup &)
{
    return std::make_unique<Settling>();
}

void add_fakes(Registry &registry, Traces &traces, Watch &watch)
{
    registry.add<LinearSolver>("blind", {}, std::bind_front(make_blind, std::cref(registry)));
    registry.add<LinearSolver>("hiding", {}, std::bind_front(make_hiding, std::cref(registry)));
    registry.add<Barrier>("recorded", {}, recorded(traces));
    registry.add<Barrier>("shifting", {}, shifting(watch));
    registry.add<Globalization>("watched", {}, watched(watch));
    registry.add<Globalization>("resting", {}, resting(watch));
    registry.add<Correction>("retry", {}, make_retry);
    registry.add<Correction>("infinite", {}, make_infinite);
    registry.add<Correction>("overflow", {}, make_overflow);
    registry.add<Globalization>("counted", {}, make_counted);
    registry.add<Globalization>("refused", {}, make_refused);
    registry.add<Globalization>("middle", {}, make_middle);
    registry.add<Globalization>("hesitant", {}, hesitant(watch));
    registry.add<Refining>("poisoned", {}, make_poisoned);
    registry.add<Refining>("settling", {}, make_settling);
    registry.add<Refining>("measured", {}, measured(watch));
}

std::string field(const Event &event, std::string_view name)
{
    for (const biyos::Field &entry : event.fields)
    {
        if (entry.name == name)
        {
            return entry.value;
        }
    }
    return {};
}

Real number(const Event &event, std::string_view name)
{
    return std::stod(field(event, name));
}

Real departure(const Events &iterations)
{
    const Real before = number(iterations.at(0), "dual");
    const Real after = number(iterations.at(1), "dual");
    return after - (1.0 - number(iterations.at(1), "zstep")) * before;
}

std::uint64_t bits_of(Real value)
{
    return std::bit_cast<std::uint64_t>(value);
}

Bits bits_of(const Reals &values)
{
    Bits bits;
    for (const Real value : values)
    {
        bits.push_back(bits_of(value));
    }
    return bits;
}

Real bound_products_of(std::span<const Real> u, std::span<const Real> w)
{
    Real largest = 0.0;
    for (std::size_t i = 0; i < u.size(); ++i)
    {
        largest = (std::max)(largest, std::abs(u[i] * w[i]));
    }
    return largest;
}

Real lagrangian(Problem &problem, const Reals &x, std::span<const Real> lambda)
{
    Reals rows(lambda.size());
    problem.rows(x, rows);
    return problem.objective(x) - std::inner_product(rows.begin(), rows.end(), lambda.begin(), 0.0);
}

Reals differenced(Problem &problem, const Reals &x, std::span<const Real> lambda)
{
    Reals slopes;
    for (std::size_t j = 0; j < x.size(); ++j)
    {
        Reals ahead = x;
        Reals behind = x;
        ahead[j] += kSpacing;
        behind[j] -= kSpacing;
        const Real change =
            lagrangian(problem, ahead, lambda) - lagrangian(problem, behind, lambda);
        slopes.push_back(change / (2.0 * kSpacing));
    }
    return slopes;
}

std::vector<Bits> bits_of(const Outcome &outcome)
{
    return {bits_of(outcome.iterate.x),
            bits_of(outcome.iterate.s),
            bits_of(outcome.iterate.lambda),
            bits_of(outcome.iterate.w)};
}

void expect_near(std::span<const Real> values, const Reals &expected)
{
    ASSERT_EQ(values.size(), expected.size());
    for (std::size_t i = 0; i < values.size(); ++i)
    {
        EXPECT_NEAR(values[i], expected[i], kNear) << i;
    }
}

void expect_local(const Outcome &outcome)
{
    EXPECT_EQ(outcome.report.status, TerminationStatus::LocallySolved);
    EXPECT_EQ(outcome.report.claim, Claim::Local);
}

void expect_numeric(const Outcome &outcome)
{
    EXPECT_EQ(outcome.report.status, TerminationStatus::NumericalTrouble);
    EXPECT_EQ(outcome.report.claim, Claim::None);
}

void expect_stuck(const Outcome &outcome, std::string_view text)
{
    expect_numeric(outcome);
    EXPECT_EQ(outcome.stuck, text);
    EXPECT_LE(outcome.share, 1.0);
}

class Strict final : public Exit
{
  public:
    explicit Strict(Real lower) : lower_(lower) {}

    Ruling judge(const Iterate &iterate) override
    {
        const Real product = iterate.w[0] * (iterate.x[0] - lower_);
        return {.accepted = std::abs(product) <= kStrict,
                .excused = product <= kStrict,
                .threshold = kStrict};
    }

  private:
    Real lower_;
};

class Witness final : public Exit
{
  public:
    explicit Witness(Real least = kInfinity) : least_(least) {}

    Ruling judge(const Iterate &iterate) override
    {
        lambda = iterate.lambda;
        return {.accepted = (std::ranges::max)(iterate.w) >= least_};
    }

    Reals lambda;

  private:
    Real least_;
};

class Doubting final : public Exit
{
  public:
    explicit Doubting(Index doubts, bool leaves = false) : doubts_(doubts), leaves_(leaves) {}

    Ruling judge(const Iterate &) override { return {.accepted = leaves_ && asked > 0}; }
    Proof prove(const Iterate &) override
    {
        ++asked;
        return asked > doubts_ ? Proof::Local : Proof::Open;
    }

    Index asked = 0;

  private:
    Index doubts_;
    bool leaves_;
};

struct Docket
{
    Index judged = 0;
    bool raise = false;
    std::vector<Index> phases;
    Reals thresholds;
    Reals scales;
};

class Floored final : public Barrier
{
  public:
    explicit Floored(Docket &docket) : docket_(docket) {}

    Real start() const noexcept override { return kStart; }

  private:
    Real do_update(Real mu, const Subproblem &subproblem, Probe &) noexcept override;

    Docket &docket_;
};

Real Floored::do_update(Real, const Subproblem &subproblem, Probe &) noexcept
{
    docket_.phases.push_back(docket_.judged);
    docket_.thresholds.push_back(subproblem.threshold);
    docket_.scales.push_back(subproblem.scale);
    if (std::exchange(docket_.raise, false))
    {
        return kRaised;
    }
    return Tolerances::barrier_floor(subproblem.threshold);
}

Factory<Barrier> floored(Docket &docket)
{
    return [&docket](const Lookup &) { return std::make_unique<Floored>(docket); };
}

class Sequence final : public Exit
{
  public:
    Sequence(Docket &docket, std::span<const Real> rulings) : docket_(docket), rulings_(rulings) {}

    Ruling judge(const Iterate &) override
    {
        const std::size_t at = to_size(docket_.judged++);
        docket_.raise = true;
        if (at == rulings_.size())
        {
            return {.accepted = true};
        }
        return {.accepted = false, .threshold = rulings_[at]};
    }

  private:
    Docket &docket_;
    std::span<const Real> rulings_;
};

class EngineTest : public testing::Test
{
  protected:
    void SetUp() override
    {
        biyos::solver::add_bricks(env.registry(), env.pool());
        add_fakes(env.registry(), traces, watch);
        env.events().add_hook(EventKind::Iteration, EventLevel::Info, keep(iterations));
        env.events().add_hook(EventKind::Message, EventLevel::Warning, keep(warnings));
        env.events().add_hook(EventKind::Message, EventLevel::Info, keep(messages));
    }

    static biyos::Hook keep(Events &events)
    {
        return [&events](const Event &event) { events.push_back(event); };
    }

    Outcome solve(Problem &problem, const Reals &start, Exit *referee = nullptr)
    {
        Form form = Form::build(problem, lookup, timing);
        const Deadline deadline(lookup, env.clock(), env.interrupt());
        Engine engine(form,
                      roles_of(env.registry(), lookup, form, timing),
                      env.registry(),
                      lookup,
                      Stopping::Kkt,
                      slots_of(Stopping::Kkt),
                      deadline,
                      timing);
        return engine.run(start, 0, referee);
    }

    Outcome closed(Problem &problem)
    {
        Form form = Form::build(problem, lookup, timing);
        const Deadline deadline(lookup, env.clock(), env.interrupt());
        Engine engine(form,
                      roles_of(env.registry(), lookup, form, timing),
                      env.registry(),
                      lookup,
                      Stopping::Auto,
                      slots_of(Stopping::Auto),
                      deadline,
                      timing);
        return engine.run(Reals{1.0}, 0, nullptr);
    }

    Reals selected(Problem &problem, const Outcome &outcome)
    {
        const Form form = Form::build(problem, lookup, timing);
        const Blocks blocks(form);
        Reals u(biyos::to_size(blocks.size()));
        blocks.select(outcome.iterate.x, outcome.iterate.s, u);
        return u;
    }

    void expect_moved(Problem &problem, const Reals &start)
    {
        options.set_string(Option::IpmGlobalize, "refused");
        const Outcome outcome = solve(problem, start);
        expect_stuck(outcome, kRefused);
        const Check &feasibility = check_of(outcome.report, kFeasibility);
        EXPECT_EQ(feasibility.verdict, Verdict::Passed);
        EXPECT_NEAR(feasibility.value, kMissed, kTight);
        ASSERT_EQ(messages.size(), 1U);
        EXPECT_EQ(messages[0].level, EventLevel::Info);
        EXPECT_EQ(messages[0].module, "ipm");
        EXPECT_EQ(messages[0].text, kMoved);
        ASSERT_EQ(iterations.size(), 2U);
        EXPECT_GT(number(iterations[0], "primal"), 0.0);
        EXPECT_EQ(number(iterations[1], "primal"), 0.0);
        EXPECT_EQ(field(iterations[1], "step"), "0");
        EXPECT_EQ(field(iterations[1], "trials"), "0");
    }

    Real repriced(Quadratic &problem, Real lambda)
    {
        options.set_string(Option::IpmGlobalize, "refused");
        options.set_string(Option::IpmStart, "push");
        problem.set_multipliers({lambda});
        Witness witness;
        const Outcome outcome = solve(problem, {1.0 + kMissed, 0.0}, &witness);
        EXPECT_EQ(iterations.size(), 2U);
        EXPECT_EQ(outcome.iterate.lambda[0], lambda);
        return witness.lambda[0];
    }

    std::string zero_warning()
    {
        warnings.clear();
        Quadratic problem = ray(1.0);
        EXPECT_EQ(solve(problem, {1.0}).report.status, TerminationStatus::IterationLimit);
        EXPECT_EQ(warnings.size(), 1U);
        if (warnings.empty())
        {
            return {};
        }
        EXPECT_EQ(warnings[0].module, "ipm");
        return warnings[0].text;
    }

    Duals duals(Problem &problem, const Outcome &outcome)
    {
        const Form form = Form::build(problem, lookup, timing);
        const Blocks blocks(form);
        return blocks.duals(outcome.iterate.w);
    }

    Env env;
    Options options{env};
    Lookup lookup{options};
    TimingTree tree;
    Timing timing{env.stream(), tree};
    Events iterations;
    Events warnings;
    Events messages;
    Traces traces;
    Watch watch;
};

}

TEST_F(EngineTest, Equality)
{
    Quadratic problem = equality();
    const Outcome outcome = solve(problem, {0.0, 0.0});
    expect_local(outcome);
    expect_near(outcome.iterate.x, {1.0, 1.0});
    expect_near(outcome.iterate.lambda, {1.0});
    EXPECT_TRUE(messages.empty());
}

TEST_F(EngineTest, Estimated)
{
    options.set_string(Option::IpmStart, "lsq");
    Quadratic problem = equality();
    const Outcome outcome = solve(problem, {1.0, 1.0});
    expect_local(outcome);
    EXPECT_EQ(outcome.iterations, 0);
    expect_near(outcome.iterate.lambda, {1.0});
}

TEST_F(EngineTest, Confirmed)
{
    options.set_string(Option::IpmStart, "lsq");
    Quadratic problem = equality();
    Counting referee(2);
    const Outcome outcome = solve(problem, {1.0, 1.0}, &referee);
    expect_local(outcome);
    EXPECT_EQ(referee.runs, 2);
    EXPECT_EQ(outcome.iterations, 1);
}

TEST_F(EngineTest, Unconfirmed)
{
    options.set_string(Option::IpmStart, "lsq");
    Quadratic problem = equality();
    Counting never(0);
    const Outcome outcome = solve(problem, {1.0, 1.0}, &never);
    EXPECT_EQ(outcome.report.status, TerminationStatus::NumericalTrouble);
    EXPECT_EQ(outcome.report.claim, Claim::None);
    EXPECT_EQ(outcome.iterations, 2);
    EXPECT_EQ(never.runs, 4);
}

TEST_F(EngineTest, Ruled)
{
    options.set_int(Option::IterationLimit, 100);
    Quadratic problem = ray(kSteep);
    Strict referee(0.0);
    const Outcome outcome = solve(problem, {1.0}, &referee);
    expect_local(outcome);
}

TEST_F(EngineTest, Crossed)
{
    Quadratic problem = ray(kSteep);
    const Outcome outcome = closed(problem);
    expect_local(outcome);
    EXPECT_EQ(outcome.misses, Misses::Counted);
    EXPECT_LE(kSteep * std::abs(outcome.iterate.x[0]), Tolerances(lookup).gap().relative);
    ASSERT_FALSE(messages.empty());
    EXPECT_EQ(messages[0].text, kBack);
}

TEST_F(EngineTest, Rulings)
{
    const Reals rulings{kLenient, kTight, kLenient};
    Docket docket;
    env.registry().add<Barrier>("floored", {}, floored(docket));
    options.set_string(Option::IpmBarrier, "floored");
    Quadratic problem = ray(1.0);
    Sequence referee(docket, rulings);
    expect_local(solve(problem, {1.0}, &referee));
    ASSERT_EQ(docket.judged, std::ssize(rulings) + 1);
    const Index tight = 2;
    EXPECT_GE(std::ranges::count(docket.phases, tight), 2);
    const Band band = Tolerances(lookup).complementarity();
    for (std::size_t k = 0; k < docket.phases.size(); ++k)
    {
        SCOPED_TRACE(k);
        const Real engine = threshold_of(docket.scales[k], band);
        const Real expected = docket.phases[k] == tight ? kTight : engine;
        EXPECT_EQ(bits_of(docket.thresholds[k]), bits_of(expected));
    }
}

TEST_F(EngineTest, Bounds)
{
    Quadratic problem = boxed();
    const Outcome outcome = solve(problem, {0.5, 0.5});
    expect_local(outcome);
    expect_near(outcome.iterate.x, {1.0, 0.0});
    const Duals found = duals(problem, outcome);
    expect_near(found.zl, {0.0, 1.0});
    expect_near(found.zu, {1.0, 0.0});
}

TEST_F(EngineTest, Thin)
{
    for (const char *barrier : {"monotone", "quality", "probing", "centrality"})
    {
        for (const char *start : {"push", "lsq"})
        {
            SCOPED_TRACE(testing::Message() << barrier << " " << start);
            options.set_string(Option::IpmBarrier, barrier);
            options.set_string(Option::IpmStart, start);
            Quadratic problem = thin();
            const Outcome outcome = solve(problem, {0.0, 0.0});
            expect_local(outcome);
            EXPECT_NEAR(outcome.iterate.x[0] + outcome.iterate.x[1], -1.0, kNear);
        }
    }
}

TEST_F(EngineTest, Multipliers)
{
    options.set_int(Option::IterationLimit, 0);
    Quadratic problem = ray(1.0);
    problem.set_multipliers({}, {1e12});
    const Outcome outcome = solve(problem, {1.0});
    const Real slack = selected(problem, outcome)[0];
    EXPECT_EQ(duals(problem, outcome).zl[0], Boundary::kDeviation * Monotone::kStart / slack);
}

TEST_F(EngineTest, Inequality)
{
    Quadratic problem = inequality();
    const Outcome outcome = solve(problem, {0.0, 0.0});
    expect_local(outcome);
    expect_near(outcome.iterate.x, {1.0, 1.0});
    expect_near(outcome.iterate.lambda, {-2.0, 0.0});
}

TEST_F(EngineTest, Exponential)
{
    Exponential problem(Fault::None);
    const Outcome outcome = solve(problem, {0.0, 0.0});
    expect_local(outcome);
    expect_near(outcome.iterate.x, {0.5, 0.5});
    expect_near(outcome.iterate.lambda, {std::exp(0.5), 0.0});
    expect_near(duals(problem, outcome).zu, {0.0});
}

TEST_F(EngineTest, Limit)
{
    options.set_int(Option::IterationLimit, 2);
    Quadratic problem = boxed();
    const Outcome outcome = solve(problem, {0.5, 0.5});
    EXPECT_EQ(outcome.report.status, TerminationStatus::IterationLimit);
    EXPECT_EQ(outcome.report.claim, Claim::None);
    EXPECT_EQ(outcome.iterations, 2);
}

TEST_F(EngineTest, Unconverged)
{
    options.set_int(Option::IterationLimit, 2);
    Quadratic problem = boxed();
    Counting referee(1);
    const Outcome outcome = solve(problem, {0.5, 0.5}, &referee);
    EXPECT_EQ(outcome.report.status, TerminationStatus::IterationLimit);
    EXPECT_EQ(referee.runs, 0);
}

TEST_F(EngineTest, Interrupt)
{
    Quadratic problem = boxed();
    Form form = Form::build(problem, lookup, timing);
    const Deadline deadline(lookup, env.clock(), env.interrupt());
    env.interrupt().request();
    const Outcome outcome = biyos::ipm::solve(form,
                                              {.start = Reals{0.5, 0.5}},
                                              env.registry(),
                                              lookup,
                                              Stopping::Kkt,
                                              deadline,
                                              timing,
                                              nullptr);
    EXPECT_EQ(outcome.report.status, TerminationStatus::UserStop);
    EXPECT_EQ(outcome.report.claim, Claim::None);
    EXPECT_EQ(outcome.iterations, 0);
}

TEST_F(EngineTest, Nan)
{
    const std::vector<std::pair<Fault, std::string>> cases{
        {Fault::Objective, "the objective is not finite"},
        {Fault::Gradient, "the objective is not finite"},
        {Fault::Row, "row 1 is not finite"},
        {Fault::Jacobian, "row 1 is not finite"}};
    for (const auto &[fault, text] : cases)
    {
        SCOPED_TRACE(text);
        warnings.clear();
        Exponential problem(fault);
        const Outcome outcome = solve(problem, {0.0, 0.0});
        expect_numeric(outcome);
        EXPECT_EQ(outcome.iterations, 0);
        ASSERT_EQ(warnings.size(), 1U);
        EXPECT_EQ(warnings[0].module, "ipm");
        EXPECT_EQ(warnings[0].text, text);
    }
}

TEST_F(EngineTest, Hessian)
{
    Exponential problem(Fault::Hessian);
    const Outcome outcome = solve(problem, {0.0, 0.0});
    expect_numeric(outcome);
    ASSERT_EQ(warnings.size(), 1U);
    EXPECT_EQ(warnings[0].text, "the Hessian is not finite");
}

TEST_F(EngineTest, Overflow)
{
    options.set_string(Option::IpmCorrect, "fixed");
    options.set_string(Option::IpmGlobalize, "none");
    for (const std::string &name : env.registry().names<LinearSolver>())
    {
        SCOPED_TRACE(name);
        options.set_string(Option::LinalgFactor, name);
        warnings.clear();
        Quadratic problem = ray(1e301, -kInfinity);
        const Outcome outcome = solve(problem, {0.0});
        expect_numeric(outcome);
        ASSERT_EQ(warnings.size(), 1U);
        EXPECT_EQ(warnings[0].text, "the Newton direction is not finite");
    }
}

TEST_F(EngineTest, Residual)
{
    options.set_string(Option::IpmCorrect, "fixed");
    for (const std::string &name : env.registry().names<LinearSolver>())
    {
        SCOPED_TRACE(name);
        options.set_string(Option::LinalgFactor, name);
        warnings.clear();
        Quadratic problem = below(-kHuge);
        const Outcome outcome = solve(problem, {kHuge});
        expect_numeric(outcome);
        ASSERT_EQ(warnings.size(), 1U);
        EXPECT_EQ(warnings[0].text, "the Newton direction is not finite");
    }
}

TEST_F(EngineTest, Direction)
{
    options.set_string(Option::LinalgRefine, "poisoned");
    Quadratic problem = boxed();
    const Outcome outcome = solve(problem, {0.5, 0.5});
    expect_numeric(outcome);
    ASSERT_EQ(warnings.size(), 1U);
    EXPECT_EQ(warnings[0].text, "the Newton direction is not finite");
}

TEST_F(EngineTest, Chain)
{
    options.set_string(Option::IpmCorrect, "fixed");
    options.set_int(Option::IterationLimit, 1);
    for (const char *kkt : {"augmented", "normal"})
    {
        SCOPED_TRACE(kkt);
        options.set_string(Option::IpmKkt, kkt);
        iterations.clear();
        Chain problem(kLinks);
        const Outcome outcome = solve(problem, Reals(to_size(kLinks), kLinkStart));
        EXPECT_EQ(outcome.report.status, TerminationStatus::IterationLimit);
        EXPECT_TRUE(warnings.empty());
        ASSERT_EQ(iterations.size(), 2U);
        EXPECT_EQ(field(iterations[1], "deltac"), text_of(Fixed::kDelta));
        EXPECT_NE(field(iterations[1], "factors"), "1");
    }
}

TEST_F(EngineTest, Filter)
{
    Hyperbolic problem;
    options.set_int(Option::IterationLimit, 100);
    options.set_string(Option::IpmGlobalize, "none");
    EXPECT_EQ(solve(problem, {2.0, 2.0}).report.status, TerminationStatus::IterationLimit);
    EXPECT_EQ(field(iterations.back(), "accept"), "none");
    iterations.clear();
    options.set_string(Option::IpmGlobalize, "filter");
    const Outcome outcome = solve(problem, {2.0, 2.0});
    expect_local(outcome);
    expect_near(outcome.iterate.x, {0.0, 0.0});
    EXPECT_EQ(field(iterations[0], "theta"), "0");
    EXPECT_EQ(field(iterations[1], "accept"), "objective");
}

TEST_F(EngineTest, Steep)
{
    for (const char *globalize : {"none", "filter"})
    {
        SCOPED_TRACE(globalize);
        options.set_string(Option::IpmGlobalize, globalize);
        iterations.clear();
        Steep problem;
        const Outcome outcome = solve(problem, {-3.0});
        expect_local(outcome);
        expect_near(outcome.iterate.x, {std::log(2.0)});
        ASSERT_GE(iterations.size(), 3U);
        EXPECT_EQ(field(iterations[1], "step"), "0.125");
        EXPECT_EQ(field(iterations[1], "trials"), "4");
        EXPECT_EQ(field(iterations[1], "nonfinite"), "3");
        EXPECT_EQ(field(iterations[2], "nonfinite"), "0");
    }
}

TEST_F(EngineTest, Cycle)
{
    options.set_string(Option::IpmGlobalize, "filter");
    Sextic problem;
    const Outcome outcome = solve(problem, {0.0});
    expect_local(outcome);
    expect_near(outcome.iterate.x, {-1.0});
    EXPECT_LE(iterations.size(), 3U);
}

TEST_F(EngineTest, Corners)
{
    options.set_string(Option::IpmGlobalize, "filter");
    Quadratic problem = circle();
    const Outcome outcome = solve(problem, {5.0, 1.0});
    expect_local(outcome);
    expect_near(outcome.iterate.x, {std::sqrt(8.0), 0.0});
    ASSERT_GE(iterations.size(), 2U);
    EXPECT_GT(number(iterations[1], "obj"), number(iterations[0], "obj"));
    EXPECT_LT(number(iterations[1], "theta"), number(iterations[0], "theta"));
    for (std::size_t k = 1; k < iterations.size(); ++k)
    {
        EXPECT_EQ(field(iterations[k], "accept"), "feasibility") << k;
    }
}

TEST_F(EngineTest, Maratos)
{
    options.set_string(Option::IpmGlobalize, "filter");
    Quadratic problem = unit_circle();
    const Outcome outcome = solve(problem, {std::cos(0.1), std::sin(0.1)});
    expect_local(outcome);
    expect_near(outcome.iterate.x, {1.0, 0.0});
    ASSERT_GE(iterations.size(), 3U);
    EXPECT_EQ(field(iterations[2], "trials"), "2");
    EXPECT_LT(number(iterations[2], "theta"), number(iterations[1], "theta"));
    for (std::size_t k = 1; k < iterations.size(); ++k)
    {
        EXPECT_EQ(field(iterations[k], "step"), "1") << k;
    }
}

TEST_F(EngineTest, Ceiling)
{
    options.set_string(Option::IpmGlobalize, "filter");
    Quadratic problem = unit_circle();
    const Outcome outcome = solve(problem, {std::cos(1.0), std::sin(1.0)});
    expect_local(outcome);
    expect_near(outcome.iterate.x, {1.0, 0.0});
    ASSERT_GE(iterations.size(), 2U);
    EXPECT_EQ(field(iterations[0], "theta"), "0");
    EXPECT_EQ(field(iterations[1], "step"), "1");
    EXPECT_EQ(field(iterations[1], "trials"), "1");
    EXPECT_GT(number(iterations[1], "primal"), 1e-2);
}

TEST_F(EngineTest, Search)
{
    options.set_string(Option::IpmGlobalize, "refused");
    Quadratic problem = boxed();
    const Outcome outcome = solve(problem, {0.5, 0.5});
    expect_stuck(outcome, kRefused);
    EXPECT_EQ(outcome.iterations, 0);
    EXPECT_TRUE(warnings.empty());
}

TEST_F(EngineTest, Loosened)
{
    Quadratic problem = below(1.0);
    expect_moved(problem, {1.0 + kMissed});
}

TEST_F(EngineTest, Judged)
{
    options.set_string(Option::IpmGlobalize, "refused");
    Quadratic problem = loose();
    Counting referee(1);
    const Outcome outcome = solve(problem, {1.0 + kMissed, 0.0}, &referee);
    expect_numeric(outcome);
    EXPECT_EQ(referee.runs, 1);
    EXPECT_EQ(outcome.iterations, 0);
    ASSERT_EQ(messages.size(), 1U);
    EXPECT_EQ(messages[0].text, "no step improves the point, which passes the convergence tests");
    EXPECT_EQ(messages[0].level, EventLevel::Info);
}

TEST_F(EngineTest, Rejudged)
{
    options.set_string(Option::IpmGlobalize, "refused");
    Quadratic problem = loose();
    Counting never(0);
    const Outcome outcome = solve(problem, {1.0 + kMissed, 0.0}, &never);
    expect_stuck(outcome, kRefused);
    EXPECT_EQ(never.runs, 3);
    EXPECT_EQ(outcome.iterations, 1);
    ASSERT_EQ(messages.size(), 1U);
    EXPECT_EQ(messages[0].text, kMoved);
}

TEST_F(EngineTest, Recentred)
{
    options.set_string(Option::IpmGlobalize, "refused");
    Quadratic problem = between(0.0, 1.0);
    Witness witness(kLarge);
    const Outcome outcome = solve(problem, {1.0 + kMissed}, &witness);
    ASSERT_EQ(iterations.size(), 2U);
    const Real mu = number(iterations[1], "mu");
    const Real gap = kShare * Tolerances(lookup).allowance(1.0, {});
    const Duals sides = duals(problem, outcome);
    EXPECT_EQ(outcome.iterate.s[0], 1.0 + kMissed);
    EXPECT_NEAR(sides.vu[0] * gap, mu, kNear * mu);
    EXPECT_EQ(sides.vl[0], 1.0);
}

TEST_F(EngineTest, Reverted)
{
    options.set_string(Option::IpmGlobalize, "refused");
    Quadratic problem = between(0.0, 1.0);
    Witness witness;
    for (const Index limit : {1, 100})
    {
        SCOPED_TRACE(limit);
        options.set_int(Option::IterationLimit, limit);
        for (Exit *const referee : std::array<Exit *, 2>{nullptr, &witness})
        {
            const Outcome outcome = solve(problem, {1.0 + kMissed}, referee);
            EXPECT_EQ(outcome.report.claim, Claim::None);
            EXPECT_EQ(outcome.iterate.w, (Reals{1.0, 1.0}));
        }
    }
}

TEST_F(EngineTest, Outdated)
{
    options.set_string(Option::IpmGlobalize, "middle");
    options.set_int(Option::IterationLimit, 2);
    Quadratic problem = between(0.0, 1.0);
    const Outcome outcome = solve(problem, {1.0 + kMissed});
    EXPECT_EQ(outcome.report.status, TerminationStatus::IterationLimit);
    ASSERT_EQ(iterations.size(), 3U);
    EXPECT_GT(number(iterations[2], "step"), 0.0);
    EXPECT_NE(outcome.iterate.w[0], 1.0);
    EXPECT_NE(outcome.iterate.w[1], 1.0);
}

TEST_F(EngineTest, Dropped)
{
    Quadratic problem = loose();
    EXPECT_EQ(repriced(problem, 1e9), 0.0);
}

TEST_F(EngineTest, Priced)
{
    Quadratic problem = loose();
    EXPECT_EQ(repriced(problem, 0.5), 0.5);
}

TEST_F(EngineTest, Tied)
{
    Quadratic problem = sloped(1e12);
    EXPECT_EQ(repriced(problem, 1e9), 1e9);
}

TEST_F(EngineTest, LoosenedTarget)
{
    Quadratic problem = loose();
    expect_moved(problem, {1.0 + kMissed, 0.0});
}

TEST_F(EngineTest, Strengthened)
{
    options.set_string(Option::IpmGlobalize, "hesitant");
    options.set_int(Option::IterationLimit, 1);
    Quadratic problem = boxed();
    const Outcome outcome = solve(problem, {0.5, 0.5});
    EXPECT_EQ(outcome.report.status, TerminationStatus::IterationLimit);
    EXPECT_TRUE(warnings.empty());
    ASSERT_EQ(iterations.size(), 2U);
    EXPECT_EQ(field(iterations[1], "delta"), text_of(Inertial::kStart));
    EXPECT_EQ(field(iterations[1], "factors"), "2");
    ASSERT_EQ(watch.slopes.size(), 2U);
    EXPECT_NE(bits_of(watch.slopes[0]), bits_of(watch.slopes[1]));
}

TEST_F(EngineTest, StoppedStrengthening)
{
    Registry &registry = env.registry();
    const auto halting =
        std::bind_front(make_halting, std::cref(registry), std::ref(env.interrupt()));
    registry.add<LinearSolver>("halting", {}, halting);
    options.set_string(Option::IpmGlobalize, "hesitant");
    options.set_string(Option::LinalgFactor, "halting");
    Quadratic problem = boxed();
    const Outcome outcome = solve(problem, {0.5, 0.5});
    EXPECT_EQ(outcome.report.status, TerminationStatus::UserStop);
    EXPECT_EQ(outcome.report.claim, Claim::None);
    EXPECT_EQ(outcome.iterations, 0);
    EXPECT_TRUE(warnings.empty());
}

TEST_F(EngineTest, SpoiledStrengthening)
{
    Registry &registry = env.registry();
    registry.add<LinearSolver>("spoiling", {}, std::bind_front(make_spoiling, std::cref(registry)));
    options.set_string(Option::IpmGlobalize, "hesitant");
    options.set_string(Option::LinalgFactor, "spoiling");
    Quadratic problem = boxed();
    const Outcome outcome = solve(problem, {0.5, 0.5});
    expect_numeric(outcome);
    EXPECT_EQ(outcome.iterations, 0);
    ASSERT_EQ(warnings.size(), 1U);
    EXPECT_EQ(warnings[0].text, "the Newton direction is not finite");
}

TEST_F(EngineTest, Restored)
{
    options.set_string(Option::IpmGlobalize, "hesitant");
    options.set_int(Option::IterationLimit, 1);
    Quadratic problem = equality();
    const Outcome outcome = solve(problem, {0.0, 0.0});
    EXPECT_EQ(outcome.report.status, TerminationStatus::IterationLimit);
    EXPECT_EQ(watch.slopes.size(), 1U);
}

TEST_F(EngineTest, Overflowed)
{
    options.set_string(Option::IpmGlobalize, "hesitant");
    options.set_string(Option::IpmCorrect, "overflow");
    Quadratic problem = boxed();
    expect_numeric(solve(problem, {0.5, 0.5}));
    ASSERT_EQ(warnings.size(), 1U);
    EXPECT_EQ(warnings[0].text, "the KKT matrix is not finite");
}

TEST_F(EngineTest, Unstrengthened)
{
    options.set_string(Option::IpmGlobalize, "hesitant");
    options.set_string(Option::IpmCorrect, "retry");
    Quadratic problem = boxed();
    expect_stuck(solve(problem, {0.5, 0.5}), kRefused);
    EXPECT_TRUE(warnings.empty());
}

TEST_F(EngineTest, Inertia)
{
    options.set_string(Option::IpmCorrect, "fixed");
    Quadratic problem = concave();
    const Outcome outcome = solve(problem, {1.0});
    expect_stuck(outcome, "the KKT matrix has the wrong inertia");
    EXPECT_TRUE(warnings.empty());
}

TEST_F(EngineTest, Normal)
{
    Quadratic augmented = linear();
    const Outcome expected = solve(augmented, {1.0, 0.5, 0.5});
    expect_local(expected);
    expect_near(expected.iterate.x, {1.5, 0.5, 0.0});
    options.set_string(Option::IpmKkt, "normal");
    Quadratic normal = linear();
    const Outcome outcome = solve(normal, {1.0, 0.5, 0.5});
    expect_local(outcome);
    EXPECT_EQ(outcome.iterations, expected.iterations);
    expect_near(outcome.iterate.x, expected.iterate.x);
    expect_near(outcome.iterate.lambda, expected.iterate.lambda);
}

TEST_F(EngineTest, Bordered)
{
    options.set_string(Option::IpmKkt, "normal");
    for (const std::string factor : {"multifrontal", "blind"})
    {
        options.set_string(Option::LinalgFactor, factor);
        const std::unique_ptr<Sparse> problem = covered(kTall, kTall - 1);
        const Outcome outcome = solve(*problem, Reals(to_size(kTall), 0.5));
        expect_local(outcome);
        EXPECT_NEAR(outcome.iterate.x.front(), 0.5, kNear) << factor;
        EXPECT_NEAR(outcome.iterate.x.back(), 1.0, kNear) << factor;
    }
}

TEST_F(EngineTest, Definite)
{
    options.set_string(Option::IpmKkt, "normal");
    options.set_string(Option::IpmCorrect, "inertia");
    options.set_string(Option::LinalgFactor, "blind");
    Quadratic problem = linear();
    const Outcome outcome = solve(problem, {1.0, 0.5, 0.5});
    expect_local(outcome);
    expect_near(outcome.iterate.x, {1.5, 0.5, 0.0});
}

TEST_F(EngineTest, Raised)
{
    options.set_string(Option::IpmKkt, "normal");
    Quadratic problem = concave();
    const Outcome outcome = solve(problem, {1.0});
    expect_local(outcome);
    expect_near(outcome.iterate.x, {kTop});
}

TEST_F(EngineTest, Nondiagonal)
{
    options.set_string(Option::IpmKkt, "normal");
    Quadratic problem = equality();
    EXPECT_EQ(failure([&] { solve(problem, {0.0, 0.0}); }),
              "unsupported: option 'ipm_kkt': normal needs a diagonal Hessian, the penalty of "
              "complements included");
}

TEST_F(EngineTest, Nonfinite)
{
    options.set_string(Option::IpmCorrect, "infinite");
    Quadratic problem = boxed();
    const Outcome outcome = solve(problem, {0.5, 0.5});
    expect_numeric(outcome);
    EXPECT_EQ(outcome.iterations, 0);
    ASSERT_EQ(warnings.size(), 1U);
    EXPECT_EQ(warnings[0].text, "the KKT matrix is not finite");
}

TEST_F(EngineTest, Underflow)
{
    options.set_string(Option::IpmCorrect, "fixed");
    options.set_string(Option::IpmGlobalize, "none");
    const Real lower = 1e9;
    Quadratic problem = ray(1e-3, lower);
    const Outcome outcome = solve(problem, {lower + 1.0});
    expect_local(outcome);
    EXPECT_TRUE(warnings.empty());
    EXPECT_TRUE(Tolerances(lookup).satisfies_lower(outcome.iterate.x[0], lower));
    const auto moved = [](const Event &event) { return field(event, "moved") == "1"; };
    EXPECT_EQ(std::ranges::count_if(iterations, moved), 1);
}

TEST_F(EngineTest, Twice)
{
    options.set_string(Option::IpmGlobalize, "none");
    const Real lower = 1e9;
    Quadratic problem = ray(10.0, lower);
    const Outcome outcome = solve(problem, {lower + 1.0});
    expect_numeric(outcome);
    ASSERT_EQ(warnings.size(), 1U);
    EXPECT_EQ(warnings[0].text, "the KKT matrix is not finite");
}

TEST_F(EngineTest, Null)
{
    options.set_string(Option::IpmGlobalize, "filter");
    const Real lower = 1e9;
    Quadratic problem = ray(10.0, lower);
    const Outcome outcome = solve(problem, {lower + 1.0});
    expect_stuck(outcome, kRefused);
    EXPECT_TRUE(Tolerances(lookup).satisfies_lower(outcome.iterate.x[0], lower));
    EXPECT_GT(messages.size(), 1U);
    EXPECT_LE(messages.size(), kMoves);
    EXPECT_TRUE(warnings.empty());
}

TEST_F(EngineTest, Widen)
{
    Quadratic problem = boxed();
    const Outcome outcome = solve(problem, {0.5, 0.5});
    const std::span<const TimingTree::Node> nodes = tree.nodes();
    const auto widen = std::ranges::find(nodes, "widen", &TimingTree::Node::name);
    ASSERT_NE(widen, nodes.end());
    EXPECT_EQ(nodes[widen->parent].name, "iteration");
    EXPECT_EQ(widen->count, outcome.iterations);
}

TEST_F(EngineTest, Blind)
{
    options.set_string(Option::IpmCorrect, "fixed");
    options.set_string(Option::LinalgFactor, "blind");
    Quadratic problem = equality();
    const Outcome outcome = solve(problem, {0.0, 0.0});
    expect_local(outcome);
    expect_near(outcome.iterate.x, {1.0, 1.0});
    EXPECT_TRUE(warnings.empty());
}

TEST_F(EngineTest, Nonconvex)
{
    options.set_string(Option::IpmCorrect, "inertia");
    Quadratic problem = concave();
    const Outcome outcome = solve(problem, {1.0});
    expect_local(outcome);
    expect_near(outcome.iterate.x, {kTop});
    EXPECT_GT(kConcave + outcome.iterate.w[0] / selected(problem, outcome)[0], 0.0);
    ASSERT_GE(iterations.size(), 3U);
    EXPECT_NE(field(iterations[1], "delta"), "0");
    EXPECT_GT(std::stoi(field(iterations[1], "factors")), 2);
    EXPECT_EQ(field(iterations.back(), "delta"), "0");
    EXPECT_EQ(field(iterations.back(), "factors"), "1");
    EXPECT_TRUE(warnings.empty());
}

TEST_F(EngineTest, Probing)
{
    options.set_string(Option::IpmCorrect, "inertia");
    options.set_string(Option::IpmBarrier, "probing");
    Quadratic problem = concave();
    const Outcome outcome = solve(problem, {1.0});
    expect_local(outcome);
    expect_near(outcome.iterate.x, {kTop});
}

TEST_F(EngineTest, Deficient)
{
    options.set_string(Option::IpmCorrect, "inertia");
    Quadratic problem = repeated();
    const Outcome outcome = solve(problem, {0.5, 0.5});
    expect_local(outcome);
    expect_near(outcome.iterate.x, {1.0, 1.0});
    ASSERT_GE(iterations.size(), 3U);
    const Real mu = std::stod(field(iterations[1], "mu"));
    EXPECT_EQ(field(iterations[2], "deltac"), text_of(Inertial::shift(mu)));
    ASSERT_EQ(messages.size(), 1U);
    EXPECT_EQ(messages[0].level, EventLevel::Info);
    EXPECT_EQ(messages[0].module, "ipm");
    EXPECT_EQ(messages[0].text, kSingular);
}

TEST_F(EngineTest, Dependent)
{
    options.set_string(Option::IpmGlobalize, "filter");
    options.set_string(Option::IpmCorrect, "inertia");
    Quadratic problem = dependent();
    const Outcome outcome = solve(problem, {0.0, 0.0, 0.0});
    expect_local(outcome);
    expect_near(outcome.iterate.x, {5.3267701, -2.1189986, 3.2104642});
    ASSERT_GE(iterations.size(), 2U);
    EXPECT_NE(field(iterations[1], "deltac"), "0");
    ASSERT_EQ(messages.size(), 1U);
    EXPECT_EQ(messages[0].text, kSingular);
}

TEST_F(EngineTest, Tables)
{
    options.set_string(Option::IpmGlobalize, "filter");
    options.set_string(Option::IpmCorrect, "inertia");
    options.set_int(Option::IterationLimit, 100);
    const std::vector<Reals> starts{
        {2.996, 0.767, 1.178, 1.445, 0.983, 0.941, 1.211, 2.615, 0.419, 1.697, 2.549, 0.122},
        {0.083, 2.591, 2.318, 1.775, 2.987, 1.121, 2.792, 0.611, 1.670, 2.420, 0.497, 1.181},
        {1.451, 0.347, 1.643, 1.601, 1.751, 1.487, 2.948, 1.145, 2.009, 0.377, 0.731, 0.497},
    };
    for (const Reals &start : starts)
    {
        SCOPED_TRACE(start.front());
        Quadratic problem = tables();
        expect_local(solve(problem, start));
    }
}

TEST_F(EngineTest, Inconsistent)
{
    options.set_string(Option::IpmCorrect, "inertia");
    options.set_string(Option::LinalgRefine, "measured");
    options.set_int(Option::IterationLimit, 3);
    Quadratic problem = inconsistent();
    solve(problem, {0.5});
    ASSERT_GE(iterations.size(), 2U);
    EXPECT_NE(field(iterations[1], "deltac"), "0");
    EXPECT_GT(watch.backward, kBackward);
}

TEST_F(EngineTest, Merged)
{
    options.set_string(Option::IpmGlobalize, "filter");
    options.set_string(Option::IpmCorrect, "inertia");
    Quadratic problem = merged();
    expect_local(solve(problem, {0.0, 0.0, 0.0}));
    EXPECT_EQ(std::ranges::count(messages, kSingular, &Event::text), 1);
}

TEST_F(EngineTest, Clash)
{
    options.set_string(Option::IpmGlobalize, "filter");
    options.set_string(Option::IpmCorrect, "inertia");
    options.set_int(Option::IterationLimit, 100);
    Quadratic problem = clash();
    const Outcome outcome = solve(problem, {0.0, 0.0});
    EXPECT_EQ(outcome.report.status, TerminationStatus::Infeasible);
    ASSERT_EQ(iterations.size(), 2U);
    EXPECT_NE(field(iterations.back(), "deltac"), "0");
}

TEST_F(EngineTest, Kept)
{
    options.set_string(Option::IpmKkt, "normal");
    options.set_string(Option::IpmCorrect, "fixed");
    options.set_string(Option::LinalgRefine, "measured");
    options.set_int(Option::IterationLimit, 3);
    Quadratic problem = concave();
    solve(problem, {1.0});
    ASSERT_GE(iterations.size(), 2U);
    EXPECT_GT(number(iterations[1], "delta"), Fixed::kDelta);
    EXPECT_LE(watch.backward, kBackward);
}

TEST_F(EngineTest, Saddle)
{
    options.set_string(Option::IpmGlobalize, "filter");
    options.set_string(Option::IpmCorrect, "inertia");
    Quadratic problem = saddle();
    expect_local(solve(problem, {1.0, 1.0, 1.0, 0.0, 0.0}));
    ASSERT_GE(iterations.size(), 3U);
    EXPECT_LT(number(iterations.back(), "delta"), number(iterations[2], "delta"));
}

TEST_F(EngineTest, Duplicated)
{
    options.set_string(Option::IpmCorrect, "inertia");
    options.set_string(Option::LinalgFactor, "lapack");
    Quadratic problem = duplicated();
    const Outcome outcome = solve(problem, {0.0, 0.0});
    expect_local(outcome);
    expect_near(outcome.iterate.x, {11.0 / 29.0, -33.0 / 29.0});
}

TEST_F(EngineTest, Unclaimed)
{
    Flat problem;
    const Outcome outcome = solve(problem, {0.0});
    expect_numeric(outcome);
    ASSERT_EQ(warnings.size(), 1U);
    EXPECT_EQ(warnings[0].text, "the objective is not finite");
}

TEST_F(EngineTest, Hidden)
{
    options.set_string(Option::IpmCorrect, "inertia");
    options.set_string(Option::LinalgFactor, "hiding");
    Quadratic problem = repeated();
    const Outcome outcome = solve(problem, {0.5, 0.5});
    expect_local(outcome);
    expect_near(outcome.iterate.x, {1.0, 1.0});
    ASSERT_GE(iterations.size(), 3U);
    EXPECT_EQ(field(iterations[1], "factors"), "3");
    EXPECT_EQ(field(iterations[2], "factors"), "3");
    ASSERT_EQ(messages.size(), 1U);
    EXPECT_EQ(messages[0].text, kSingular);
}

TEST_F(EngineTest, Unused)
{
    options.set_string(Option::IpmCorrect, "inertia");
    Quadratic problem = unused();
    solve(problem, {0.5, 0.0});
    ASSERT_GE(iterations.size(), 2U);
    EXPECT_EQ(field(iterations[1], "deltac"), "0");
    EXPECT_TRUE(messages.empty());
}

TEST_F(EngineTest, Loose)
{
    options.set_string(Option::IpmCorrect, "inertia");
    Quadratic problem = loose();
    const Outcome outcome = solve(problem, {0.5, 0.0});
    expect_local(outcome);
    ASSERT_GE(iterations.size(), 2U);
    EXPECT_EQ(field(iterations[1], "deltac"), "0");
    EXPECT_TRUE(messages.empty());
}

TEST_F(EngineTest, Unshifted)
{
    options.set_string(Option::IpmCorrect, "retry");
    options.set_int(Option::IterationLimit, 1);
    Quadratic problem = loose();
    solve(problem, {0.5, 0.0});
    ASSERT_EQ(iterations.size(), 2U);
    EXPECT_EQ(field(iterations[1], "factors"), "2");
    EXPECT_EQ(field(iterations[1], "deltac"), "0");
    EXPECT_TRUE(messages.empty());
}

TEST_F(EngineTest, Rowless)
{
    options.set_string(Option::IpmCorrect, "inertia");
    options.set_int(Option::IterationLimit, 1);
    Quadratic problem = rowless();
    solve(problem, {0.0});
    ASSERT_EQ(iterations.size(), 2U);
    EXPECT_EQ(field(iterations[1], "factors"), "4");
    EXPECT_TRUE(messages.empty());
}

TEST_F(EngineTest, Full)
{
    options.set_string(Option::IpmCorrect, "inertia");
    Quadratic problem = equality();
    expect_local(solve(problem, {0.0, 0.0}));
    EXPECT_TRUE(messages.empty());
}

TEST_F(EngineTest, Throw)
{
    Exponential problem(Fault::Throw);
    EXPECT_THROW(solve(problem, {0.0, 0.0}), Error);
}

TEST_F(EngineTest, Events)
{
    options.set_string(Option::IpmCorrect, "fixed");
    options.set_string(Option::IpmGlobalize, "filter");
    Exponential problem(Fault::None);
    const Outcome outcome = solve(problem, {0.0, 0.0});
    ASSERT_EQ(iterations.size(), biyos::to_size(outcome.iterations) + 1);
    const std::vector<std::string> names{
        "iter",    "obj",     "primal", "dual",      "compl", "mu",     "sigma",
        "clipped", "mode",    "step",   "zstep",     "delta", "deltac", "factors",
        "berr",    "inexact", "trials", "nonfinite", "moved", "theta",  "accept"};
    for (std::size_t k = 0; k < iterations.size(); ++k)
    {
        const Event &event = iterations[k];
        EXPECT_EQ(event.module, "ipm");
        EXPECT_EQ(event.text, "");
        ASSERT_EQ(event.fields.size(), names.size());
        for (std::size_t f = 0; f < names.size(); ++f)
        {
            EXPECT_EQ(event.fields[f].name, names[f]);
        }
        EXPECT_EQ(field(event, "iter"), text_of(biyos::to_index(k)));
        EXPECT_EQ(field(event, "trials"), k == 0 ? "0" : "1");
        EXPECT_EQ(field(event, "factors"), k == 0 ? "0" : "1");
        EXPECT_EQ(field(event, "nonfinite"), "0");
        EXPECT_EQ(field(event, "moved"), "0");
        EXPECT_EQ(field(event, "accept") == "none", k == 0);
    }
    EXPECT_EQ(field(iterations[0], "obj"), text_of(2.0));
    EXPECT_EQ(field(iterations[0], "step"), "0");
    EXPECT_EQ(field(iterations[0], "deltac"), "0");
    EXPECT_EQ(field(iterations[1], "delta"), text_of(Fixed::kDelta));
    EXPECT_EQ(field(iterations[1], "deltac"), "0");
}

TEST_F(EngineTest, Refined)
{
    Exponential problem(Fault::None);
    expect_local(solve(problem, {0.0, 0.0}));
    ASSERT_GT(iterations.size(), 1U);
    for (const Event &event : iterations)
    {
        EXPECT_LE(number(event, "berr"), kEpsilon);
        EXPECT_EQ(field(event, "inexact"), "0");
    }
}

TEST_F(EngineTest, Capped)
{
    options.set_double(Option::RefineTarget, 0.0);
    options.set_int(Option::RefineCap, 0);
    Exponential problem(Fault::None);
    solve(problem, {0.0, 0.0});
    bool inexact = false;
    for (const Event &event : iterations)
    {
        const bool missed = number(event, "berr") > 0.0;
        EXPECT_EQ(field(event, "inexact"), missed ? "1" : "0");
        inexact = inexact || missed;
    }
    EXPECT_TRUE(inexact);
}

TEST_F(EngineTest, Stalled)
{
    options.set_string(Option::LinalgRefine, "settling");
    options.set_string(Option::IpmBarrier, "probing");
    Exponential problem(Fault::None);
    expect_local(solve(problem, {0.0, 0.0}));
    ASSERT_GT(iterations.size(), 2U);
    for (std::size_t k = 0; k < iterations.size(); ++k)
    {
        const bool first = k == 1;
        EXPECT_EQ(field(iterations[k], "berr"), first ? text_of(kStalled) : "0") << k;
        EXPECT_EQ(field(iterations[k], "inexact"), first ? "1" : "0") << k;
    }
}

TEST_F(EngineTest, Threads)
{
    options.set_string(Option::IpmCorrect, "fixed");
    for (const std::string &name : env.registry().names<LinearSolver>())
    {
        SCOPED_TRACE(name);
        options.set_string(Option::LinalgFactor, name);
        options.set_int(Option::Threads, 1);
        Exponential one(Fault::None);
        const Outcome first = solve(one, {0.0, 0.0});
        options.set_int(Option::Threads, 4);
        Exponential four(Fault::None);
        const Outcome second = solve(four, {0.0, 0.0});
        expect_local(second);
        EXPECT_EQ(bits_of(first), bits_of(second));
    }
}

TEST_F(EngineTest, Target)
{
    constexpr Index kTraced = 3;
    options.set_string(Option::IpmBarrier, "recorded");
    options.set_int(Option::IterationLimit, kTraced);
    Quadratic problem = ray(200.0);
    solve(problem, {1.0});
    ASSERT_EQ(traces.size(), biyos::to_size(kTraced));
    const Traces traced = traces;
    for (Index k = 0; k < kTraced; ++k)
    {
        SCOPED_TRACE(k);
        options.set_int(Option::IterationLimit, k);
        const Outcome outcome = solve(problem, {1.0});
        const Check &stationarity = check_of(outcome.report, kStationarity);
        const Check &complementarity = check_of(outcome.report, kComplementarity);
        const Measures measured{.feasibility = check_of(outcome.report, kFeasibility),
                                .stationarity = stationarity,
                                .complementarity = complementarity,
                                .barrier = complementarity.threshold};
        const Trace &trace = traced[biyos::to_size(k)];
        EXPECT_EQ(bits_of(trace.stationarity), bits_of(stationarity.value / stationarity.scale));
        EXPECT_EQ(field(iterations.back(), "primal"), text_of(trace.primal));
        EXPECT_EQ(bits_of(trace.error), bits_of(error_of(measured)));
        EXPECT_EQ(bits_of(trace.scale), bits_of(complementarity.scale));
        EXPECT_EQ(bits_of(trace.threshold), bits_of(complementarity.threshold));
        EXPECT_EQ(bits_of(trace.u), bits_of(selected(problem, outcome)));
        EXPECT_EQ(bits_of(trace.w), bits_of(outcome.iterate.w));
    }
    EXPECT_GT(traced[1].scale, 1.0);
}

TEST_F(EngineTest, Products)
{
    constexpr Index kTraced = 4;
    const Reals start{3.0, 1.0};
    options.set_string(Option::IpmBarrier, "recorded");
    options.set_int(Option::IterationLimit, kTraced);
    Quadratic problem = outside();
    solve(problem, start);
    ASSERT_EQ(traces.size(), to_size(kTraced));
    const Traces traced = traces;
    bool charged = false;
    for (Index k = 0; k < kTraced; ++k)
    {
        SCOPED_TRACE(k);
        options.set_int(Option::IterationLimit, k);
        const Outcome outcome = solve(problem, start);
        const Trace &trace = traced[to_size(k)];
        Measures measured{.feasibility = check_of(outcome.report, kFeasibility),
                          .stationarity = check_of(outcome.report, kStationarity),
                          .complementarity = check_of(outcome.report, kComplementarity),
                          .barrier = 0.0};
        charged = charged || bits_of(trace.error) != bits_of(error_of(measured));
        measured.complementarity.value = bound_products_of(trace.u, trace.w);
        EXPECT_EQ(bits_of(trace.error), bits_of(error_of(measured)));
    }
    EXPECT_TRUE(charged);
}

TEST_F(EngineTest, Charge)
{
    constexpr Index kLimit = 4;
    Quadratic problem = outside();
    bool charged = false;
    for (Index k = 0; k < kLimit; ++k)
    {
        SCOPED_TRACE(k);
        iterations.clear();
        options.set_int(Option::IterationLimit, k);
        const Outcome outcome = solve(problem, {3.0, 1.0});
        const Real measured = check_of(outcome.report, kComplementarity).value;
        const Real bound = bound_products_of(selected(problem, outcome), outcome.iterate.w);
        charged = charged || measured > bound;
        ASSERT_FALSE(iterations.empty());
        EXPECT_EQ(field(iterations.back(), "compl"), text_of(measured));
    }
    EXPECT_TRUE(charged);
}

TEST_F(EngineTest, Primal)
{
    options.set_string(Option::IpmBarrier, "recorded");
    options.set_int(Option::IterationLimit, 1);
    Quadratic problem = equality();
    solve(problem, {0.0, 0.0});
    ASSERT_EQ(traces.size(), 1U);
    EXPECT_NEAR(traces[0].primal, 2.0, kNear);
    EXPECT_NEAR(number(iterations[0], "primal"), 2.0, kNear);
}

TEST_F(EngineTest, Fields)
{
    options.set_int(Option::IterationLimit, 0);
    Quadratic problem = ray(3.0);
    solve(problem, {1.0});
    ASSERT_EQ(iterations.size(), 1U);
    EXPECT_EQ(field(iterations[0], "primal"), "0");
    EXPECT_NEAR(number(iterations[0], "dual"), 2.0, kNear);
    EXPECT_NEAR(number(iterations[0], "compl"), 1.0, kNear);
    EXPECT_EQ(field(iterations[0], "mu"), text_of(Monotone::kStart));
    EXPECT_EQ(field(iterations[0], "sigma"), "0");
    EXPECT_EQ(field(iterations[0], "clipped"), "0");
    EXPECT_EQ(field(iterations[0], "mode"), "monotone");
}

TEST_F(EngineTest, Barrier)
{
    options.set_int(Option::IterationLimit, 1);
    Quadratic problem = ray(1.0);
    const Outcome outcome = solve(problem, {1.0});
    ASSERT_EQ(iterations.size(), 2U);
    const Real mu = number(iterations[1], "mu");
    EXPECT_LT(mu, Monotone::kStart);
    EXPECT_NEAR(selected(problem, outcome)[0], mu, kNear);
}

TEST_F(EngineTest, Sigma)
{
    options.set_string(Option::IpmBarrier, "probing");
    options.set_int(Option::IterationLimit, 0);
    Quadratic problem = ray(1.0);
    const Outcome start = solve(problem, {2.0});
    const Real average = selected(problem, start)[0] * start.iterate.w[0];
    iterations.clear();
    options.set_int(Option::IterationLimit, 1);
    solve(problem, {2.0});
    ASSERT_EQ(iterations.size(), 2U);
    EXPECT_EQ(field(iterations[0], "sigma"), "0");
    EXPECT_EQ(field(iterations[0], "mode"), "free");
    EXPECT_EQ(field(iterations[1], "mode"), "free");
    const Real sigma = number(iterations[1], "sigma");
    EXPECT_NEAR(sigma * average / number(iterations[1], "mu"), 1.0, kNear);
    iterations.clear();
    Quadratic boundless = equality();
    solve(boundless, {0.0, 0.0});
    ASSERT_EQ(iterations.size(), 2U);
    EXPECT_EQ(field(iterations[1], "sigma"), "0");
}

TEST_F(EngineTest, Fallback)
{
    options.set_string(Option::IpmCorrect, "inertia");
    options.set_string(Option::IpmBarrier, "probing");
    options.set_int(Option::IterationLimit, 10);
    Quadratic problem = ray(-1.0);
    solve(problem, {0.5});
    ASSERT_EQ(iterations.size(), 11U);
    EXPECT_EQ(field(iterations[1], "clipped"), "1");
    Index monotone = 0;
    for (std::size_t k = 1; k < iterations.size(); ++k)
    {
        EXPECT_GT(number(iterations[k], "sigma"), 0.0);
        monotone += field(iterations[k], "mode") == "monotone" ? 1 : 0;
    }
    EXPECT_GT(monotone, 0);
}

TEST_F(EngineTest, Lengths)
{
    options.set_int(Option::IterationLimit, 1);
    Quadratic problem = ray(2.0);
    const Outcome outcome = solve(problem, {1.0});
    ASSERT_EQ(iterations.size(), 2U);
    const Real mu = number(iterations[1], "mu");
    EXPECT_NEAR(number(iterations[1], "step"), Boundary::kFraction / (2.0 - mu), kNear);
    EXPECT_EQ(field(iterations[1], "zstep"), "1");
    EXPECT_NEAR(outcome.iterate.x[0], 1.0 - Boundary::kFraction, kNear);
    expect_near(outcome.iterate.w, {2.0});
}

TEST_F(EngineTest, Reset)
{
    options.set_int(Option::IterationLimit, 1);
    Quadratic problem = ray(1e12);
    const Outcome outcome = solve(problem, {1.0});
    ASSERT_EQ(iterations.size(), 2U);
    const Real mu = number(iterations[1], "mu");
    const Real cap = Boundary::kDeviation * mu / selected(problem, outcome)[0];
    EXPECT_LT(cap, 1e12);
    EXPECT_NEAR(outcome.iterate.w[0] / cap, 1.0, kNear);
}

TEST_F(EngineTest, Restart)
{
    options.set_string(Option::IpmBarrier, "shifting");
    options.set_string(Option::IpmGlobalize, "watched");
    options.set_int(Option::IterationLimit, 3);
    Quadratic problem = ray(1.0);
    const Index taken = solve(problem, {1.0}).iterations;
    EXPECT_EQ(watch.resets, 0);
    EXPECT_EQ(watch.probes, taken);
    watch.update = true;
    EXPECT_EQ(solve(problem, {1.0}).iterations, taken);
    EXPECT_EQ(watch.resets, taken);
    watch = {.update = false, .accepted = true};
    EXPECT_EQ(solve(problem, {1.0}).iterations, taken);
    EXPECT_EQ(watch.resets, taken);
    EXPECT_GT(taken, 0);
}

TEST_F(EngineTest, Reweighted)
{
    options.set_string(Option::IpmBarrier, "shifting");
    options.set_string(Option::IpmGlobalize, "watched");
    options.set_int(Option::IterationLimit, 3);
    Quadratic inner = ray(1.0);
    Weighted held(inner);
    const Index taken = solve(held, {1.0}).iterations;
    ASSERT_EQ(held.standings.size(), to_size(taken) + 1);
    expect_same(held.standings.back(), {.mu = Monotone::kStart});
    EXPECT_EQ(held.stale, 0);
    EXPECT_EQ(watch.resets, taken + 1);
    watch = {.update = true};
    Weighted problem(inner);
    EXPECT_EQ(solve(problem, {1.0}).iterations, taken);
    ASSERT_EQ(problem.standings.size(), to_size(taken) + 1);
    Real mu = Monotone::kStart;
    for (const Standing &standing : problem.standings)
    {
        EXPECT_DOUBLE_EQ(standing.mu, mu);
        EXPECT_FALSE(standing.refused);
        EXPECT_FALSE(standing.restored);
        mu *= 0.5;
    }
    EXPECT_EQ(problem.stale, 0);
    EXPECT_EQ(watch.resets, 2 * taken + 1);
}

TEST_F(EngineTest, Unchanged)
{
    options.set_string(Option::IpmBarrier, "shifting");
    options.set_string(Option::IpmGlobalize, "watched");
    Quadratic inner = boxed();
    Weighted problem(inner);
    problem.changes = false;
    options.set_int(Option::IterationLimit, 3);
    const Outcome outcome = solve(problem, {0.5, 0.5});
    EXPECT_EQ(problem.standings.size(), to_size(outcome.iterations) + 1);
    EXPECT_EQ(watch.resets, 0);
    EXPECT_EQ(problem.gradients, outcome.iterations + 1);
}

TEST_F(EngineTest, Refusal)
{
    options.set_string(Option::IpmStart, "lsq");
    options.set_string(Option::IpmBarrier, "shifting");
    Quadratic inner = equality();
    Weighted problem(inner);
    Counting referee(2);
    const Outcome outcome = solve(problem, {1.0, 1.0}, &referee);
    expect_local(outcome);
    EXPECT_EQ(referee.runs, 2);
    ASSERT_EQ(problem.standings.size(), 2U);
    expect_same(problem.standings[0], {.mu = Monotone::kStart});
    expect_same(problem.standings[1], {.mu = Monotone::kStart, .refused = true});
}

TEST_F(EngineTest, Solved)
{
    Quadratic inner = boxed();
    Weighted problem(inner);
    expect_local(solve(problem, {0.5, 0.5}));
    ASSERT_GE(problem.standings.size(), 2U);
    Real solved = Monotone::kStart;
    for (const Standing &standing : problem.standings)
    {
        EXPECT_LE(standing.mu, solved);
        EXPECT_FALSE(standing.refused);
        EXPECT_FALSE(standing.restored);
        solved = standing.mu;
    }
    EXPECT_LT(solved, Monotone::kStart);
}

TEST_F(EngineTest, Slopes)
{
    options.set_string(Option::IpmBarrier, "shifting");
    watch.update = true;
    Quadratic inner = linear({2.0, 0.0, 0.0, 0.0, 3.0, 0.0, 0.0, 0.0, 1.0});
    for (const Index limit : {1, 2, 3})
    {
        SCOPED_TRACE(limit);
        options.set_int(Option::IterationLimit, limit);
        Weighted problem(inner);
        const Outcome outcome = solve(problem, {0.5, 0.25, 1.0});
        ASSERT_EQ(problem.standings.size(), to_size(limit) + 1);
        const Reals &lambda = outcome.iterate.lambda;
        ASSERT_GT(infinity_norm(lambda), kNear);
        expect_near(problem.slopes, differenced(inner, problem.point, lambda));
    }
}

TEST_F(EngineTest, Timed)
{
    Quadratic inner = boxed();
    Weighted problem(inner);
    solve(problem, {0.5, 0.5});
    const std::span<const TimingTree::Node> nodes = tree.nodes();
    const auto timed = std::ranges::find(nodes, "standing", &TimingTree::Node::name);
    ASSERT_NE(timed, nodes.end());
    EXPECT_EQ(nodes[timed->parent].name, "iteration");
    EXPECT_EQ(to_size(timed->count), problem.standings.size());
}

TEST_F(EngineTest, Unweighted)
{
    Quadratic inner = boxed();
    Weighted problem(inner);
    problem.active = false;
    EXPECT_GT(solve(problem, {0.5, 0.5}).iterations, 0);
    EXPECT_TRUE(problem.standings.empty());
    const std::span<const TimingTree::Node> nodes = tree.nodes();
    EXPECT_EQ(std::ranges::find(nodes, "standing", &TimingTree::Node::name), nodes.end());
}

TEST_F(EngineTest, Returned)
{
    options.set_string(Option::IpmGlobalize, "hesitant");
    options.set_string(Option::IpmBarrier, "shifting");
    options.set_int(Option::IterationLimit, 12);
    watch.accepted = true;
    Quadratic inner = equality();
    Weighted problem(inner);
    solve(problem, {0.0, 0.0});
    const std::vector<Standing> &standings = problem.standings;
    const auto returned = std::ranges::find(standings, true, &Standing::restored);
    ASSERT_NE(returned, standings.end());
    expect_same(*returned, {.mu = Monotone::kStart, .restored = true});
    EXPECT_FALSE(standings.front().restored);
    EXPECT_FALSE(standings.back().restored);
}

TEST_F(EngineTest, Point)
{
    options.set_string(Option::IpmBarrier, "shifting");
    options.set_int(Option::IterationLimit, 3);
    watch.update = true;
    constexpr Real kPinned = 1.5;
    Quadratic inner = pinned(kPinned);
    Weighted problem(inner);
    const Outcome outcome = solve(problem, {1.0, kPinned});
    ASSERT_EQ(problem.point.size(), 2U);
    ASSERT_EQ(outcome.iterate.x.size(), 1U);
    EXPECT_DOUBLE_EQ(problem.point[0], outcome.iterate.x[0]);
    EXPECT_DOUBLE_EQ(problem.point[1], kPinned);
}

TEST_F(EngineTest, Retry)
{
    options.set_string(Option::IpmCorrect, "retry");
    options.set_int(Option::IterationLimit, 1);
    Quadratic problem = concave();
    const Outcome outcome = solve(problem, {1.0});
    EXPECT_EQ(outcome.report.status, TerminationStatus::IterationLimit);
    EXPECT_TRUE(warnings.empty());
    ASSERT_EQ(iterations.size(), 2U);
    EXPECT_EQ(field(iterations[1], "delta"), text_of(Retry::kShift));
    EXPECT_EQ(field(iterations[1], "factors"), "2");
}

TEST_F(EngineTest, Free)
{
    options.set_string(Option::IpmCorrect, "retry");
    options.set_int(Option::IterationLimit, 1);
    Quadratic problem = ray(1.0, -kInfinity);
    solve(problem, {0.0});
    ASSERT_EQ(iterations.size(), 2U);
    EXPECT_EQ(field(iterations[1], "factors"), "2");
    EXPECT_EQ(field(iterations[1], "deltac"), "0");
    EXPECT_TRUE(messages.empty());
}

TEST_F(EngineTest, Trials)
{
    options.set_string(Option::IpmGlobalize, "counted");
    options.set_int(Option::IterationLimit, 1);
    Quadratic problem = ray(1.0);
    solve(problem, {1.0});
    ASSERT_EQ(iterations.size(), 2U);
    EXPECT_EQ(field(iterations[1], "trials"), text_of(Counted::kTrials));
}

TEST_F(EngineTest, LargeCost)
{
    options.set_double(Option::ComplAbs, 1e-9);
    Quadratic problem = ray(1e10);
    expect_local(solve(problem, {1.0}));
}

TEST_F(EngineTest, TinyCompltol)
{
    options.set_double(Option::ComplAbs, 1e-20);
    Quadratic problem = ray(1.0);
    expect_local(solve(problem, {1.0}));
}

TEST_F(EngineTest, Unmoved)
{
    options.set_double(Option::ComplAbs, 1e-20);
    Quadratic problem = ray(1.0);
    const Outcome outcome = solve(problem, {1.0});
    expect_local(outcome);
    EXPECT_LT(outcome.iterate.x[0], kEpsilon);
    const auto moved = [](const Event &event) { return field(event, "moved") != "0"; };
    EXPECT_EQ(std::ranges::count_if(iterations, moved), 0);
}

TEST_F(EngineTest, ZeroCompltol)
{
    options.set_int(Option::IterationLimit, 2);
    options.set_double(Option::ComplAbs, 0.0);
    EXPECT_EQ(zero_warning(), "the complementarity test cannot pass with compltol_abs at zero");
    options.set_double(Option::ComplRel, 0.0);
    EXPECT_EQ(zero_warning(),
              "the complementarity test cannot pass with compltol_abs and compltol_rel at zero");
    options.drop(Option::ComplAbs);
    EXPECT_EQ(zero_warning(), "the complementarity test cannot pass with compltol_rel at zero");
}

TEST_F(EngineTest, ZeroResumed)
{
    options.set_double(Option::ComplAbs, 0.0);
    Quadratic problem = boxed();
    Form form = Form::build(problem, lookup, timing);
    const Deadline deadline(lookup, env.clock(), env.interrupt());
    Engine engine(form,
                  roles_of(env.registry(), lookup, form, timing),
                  env.registry(),
                  lookup,
                  Stopping::Kkt,
                  slots_of(Stopping::Kkt),
                  deadline,
                  timing);
    EXPECT_TRUE(warnings.empty());
    Iterate from(form.counts(), Blocks(form).size());
    std::ranges::fill(from.x, 0.5);
    std::ranges::fill(from.w, 1.0);
    Counting once(1);
    engine.resume(from, 1.0, {.first = 0}, once);
    Counting again(1);
    engine.resume(from, 1.0, {.first = 0}, again);
    ASSERT_EQ(warnings.size(), 1U);
    EXPECT_EQ(warnings[0].text, "the complementarity test cannot pass with compltol_abs at zero");
}

TEST_F(EngineTest, ZeroBoundless)
{
    options.set_double(Option::ComplAbs, 0.0);
    options.set_double(Option::ComplRel, 0.0);
    Quadratic problem = equality();
    expect_local(solve(problem, {0.0, 0.0}));
    EXPECT_TRUE(warnings.empty());
}

TEST_F(EngineTest, Exit)
{
    constexpr Real kMu = 0.25;
    constexpr Index kFirst = 5;
    options.set_string(Option::IpmBarrier, "shifting");
    Quadratic problem = boxed();
    Form form = Form::build(problem, lookup, timing);
    const Deadline deadline(lookup, env.clock(), env.interrupt());
    Engine engine(form,
                  roles_of(env.registry(), lookup, form, timing),
                  env.registry(),
                  lookup,
                  Stopping::Kkt,
                  slots_of(Stopping::Kkt),
                  deadline,
                  timing);
    Iterate from(form.counts(), Blocks(form).size());
    std::ranges::fill(from.x, 0.5);
    std::ranges::fill(from.w, 1.0);
    Counting exit(3);
    const Resumed resumed = engine.resume(from, kMu, {.first = kFirst}, exit);
    EXPECT_TRUE(resumed.exited);
    EXPECT_EQ(resumed.last, kFirst + 3);
    EXPECT_EQ(resumed.status, TerminationStatus::NotSolved);
    EXPECT_EQ(exit.runs, 3);
    ASSERT_EQ(iterations.size(), 3U);
    for (std::size_t k = 0; k < iterations.size(); ++k)
    {
        EXPECT_EQ(field(iterations[k], "iter"), text_of(kFirst + 1 + biyos::to_index(k)));
        EXPECT_EQ(field(iterations[k], "mu"), text_of(kMu));
    }
}

TEST_F(EngineTest, Bounded)
{
    options.set_string(Option::IpmBarrier, "shifting");
    Quadratic problem = boxed();
    Form form = Form::build(problem, lookup, timing);
    const Deadline deadline(lookup, env.clock(), env.interrupt());
    Engine engine(form,
                  roles_of(env.registry(), lookup, form, timing),
                  env.registry(),
                  lookup,
                  Stopping::Kkt,
                  slots_of(Stopping::Kkt),
                  deadline,
                  timing);
    Iterate from(form.counts(), Blocks(form).size());
    std::ranges::fill(from.x, 0.5);
    std::ranges::fill(from.w, 1.0);
    Counting exit(3);
    const Resumed resumed = engine.resume(from, 0.25, {.first = 5, .last = 7}, exit);
    EXPECT_FALSE(resumed.exited);
    EXPECT_EQ(resumed.last, 7);
    EXPECT_EQ(iterations.size(), 2U);
}

TEST_F(EngineTest, Doubted)
{
    Quadratic problem = boxed();
    Form form = Form::build(problem, lookup, timing);
    const Deadline deadline(lookup, env.clock(), env.interrupt());
    Engine engine(form,
                  roles_of(env.registry(), lookup, form, timing),
                  env.registry(),
                  lookup,
                  Stopping::Kkt,
                  slots_of(Stopping::Kkt),
                  deadline,
                  timing);
    Iterate from(form.counts(), Blocks(form).size());
    std::ranges::fill(from.x, 0.5);
    std::ranges::fill(from.w, 1.0);
    Doubting sure(0);
    const Resumed first = engine.resume(from, 1.0, {.first = 0}, sure);
    Doubting slow(2);
    const Resumed later = engine.resume(from, 1.0, {.first = 0}, slow);
    EXPECT_NE(first.claim, Claim::None);
    EXPECT_EQ(later.claim, first.claim);
    EXPECT_EQ(later.status, first.status);
    EXPECT_EQ(sure.asked, 1);
    EXPECT_EQ(slow.asked, 3);
    EXPECT_EQ(later.last, first.last + 2);
    const Iterate solved = engine.iterate();
    Doubting unsure(1);
    const Resumed again = engine.resume(solved, kTight, {.first = 0}, unsure);
    EXPECT_EQ(again.claim, first.claim);
    EXPECT_EQ(again.last, 1);
    EXPECT_EQ(unsure.asked, 2);
    warnings.clear();
    Doubting never(kAlways);
    const Resumed last = engine.resume(from, 1.0, {.first = 0}, never);
    EXPECT_EQ(last.claim, Claim::None);
    EXPECT_EQ(last.status, TerminationStatus::NumericalTrouble);
    EXPECT_LT(last.last, first.last + 20);
    ASSERT_EQ(warnings.size(), 1U);
    EXPECT_EQ(warnings[0].text, "the violation stops falling before a stationary point");
    Doubting leaving(kAlways, true);
    const Resumed left = engine.resume(from, 1.0, {.first = 0}, leaving);
    EXPECT_TRUE(left.exited);
    EXPECT_EQ(left.last, first.last + 1);
}

TEST_F(EngineTest, Reweighed)
{
    Sliding problem;
    Form form = Form::build(problem, lookup, timing);
    const Deadline deadline(lookup, env.clock(), env.interrupt());
    Engine engine(form,
                  roles_of(env.registry(), lookup, form, timing),
                  env.registry(),
                  lookup,
                  Stopping::Kkt,
                  slots_of(Stopping::Kkt),
                  deadline,
                  timing);
    const Iterate from(form.counts(), Blocks(form).size());
    Doubting unsure(1);
    const Resumed resumed = engine.resume(from, 1.0, {.first = 0}, unsure);
    EXPECT_NE(resumed.claim, Claim::None);
    EXPECT_EQ(resumed.last, 1);
    EXPECT_EQ(engine.iterate().x, Reals{Sliding::kCenter});
}

TEST_F(EngineTest, Eased)
{
    Quadratic problem = flat();
    Form form = Form::build(problem, lookup, timing);
    const Deadline deadline(lookup, env.clock(), env.interrupt());
    Engine engine(form,
                  roles_of(env.registry(), lookup, form, timing),
                  env.registry(),
                  lookup,
                  Stopping::Kkt,
                  slots_of(Stopping::Kkt),
                  deadline,
                  timing);
    Iterate from(form.counts(), Blocks(form).size());
    std::ranges::fill(from.x, 1.0);
    Doubting exit(kAlways);
    const Resumed resumed = engine.resume(from, 1.0, {.first = 0}, exit);
    EXPECT_EQ(resumed.claim, Claim::None);
    Reals shifts;
    for (const Event &event : iterations)
    {
        shifts.push_back(number(event, "delta"));
    }
    ASSERT_GT(shifts.size(), 2U);
    EXPECT_TRUE(std::ranges::is_sorted(shifts, std::greater<>()));
    EXPECT_TRUE(warnings.empty());
}

TEST_F(EngineTest, Cleared)
{
    options.set_string(Option::IpmBarrier, "shifting");
    Quadratic problem = boxed();
    Form form = Form::build(problem, lookup, timing);
    const Deadline deadline(lookup, env.clock(), env.interrupt());
    Engine engine(form,
                  roles_of(env.registry(), lookup, form, timing),
                  env.registry(),
                  lookup,
                  Stopping::Kkt,
                  slots_of(Stopping::Kkt),
                  deadline,
                  timing);
    EXPECT_EQ(watch.clears, 0);
    Iterate from(form.counts(), Blocks(form).size());
    std::ranges::fill(from.x, 0.5);
    std::ranges::fill(from.w, 1.0);
    Counting once(1);
    engine.resume(from, 0.25, {.first = 0}, once);
    EXPECT_EQ(watch.clears, 1);
    Counting again(1);
    engine.resume(from, 0.25, {.first = 0}, again);
    EXPECT_EQ(watch.clears, 2);
}

TEST_F(EngineTest, Uncorrected)
{
    options.set_string(Option::IpmGlobalize, "watched");
    Quadratic problem = boxed();
    Form form = Form::build(problem, lookup, timing);
    const Deadline deadline(lookup, env.clock(), env.interrupt());
    Engine engine(form,
                  roles_of(env.registry(), lookup, form, timing),
                  env.registry(),
                  lookup,
                  Stopping::Kkt,
                  slots_of(Stopping::Kkt),
                  deadline,
                  timing);
    EXPECT_TRUE(watch.corrections);
    Iterate from(form.counts(), Blocks(form).size());
    std::ranges::fill(from.x, 0.5);
    std::ranges::fill(from.w, 1.0);
    Counting exit(1);
    engine.resume(from, 0.25, {.first = 0}, exit);
    EXPECT_FALSE(watch.corrections);
}

TEST_F(EngineTest, Rows)
{
    options.set_string(Option::IpmCorrect, "fixed");
    Quadratic flat = linear();
    expect_local(solve(flat, {1.0, 0.5, 0.5}));
    EXPECT_NEAR(departure(iterations), 0.0, kNear);
    iterations.clear();
    Quadratic curved = linear(Reals(9, 0.0));
    expect_local(solve(curved, {1.0, 0.5, 0.5}));
    EXPECT_GT(std::abs(departure(iterations)), kNear);
}

TEST_F(EngineTest, Rested)
{
    options.set_string(Option::IpmBarrier, "shifting");
    options.set_string(Option::IpmGlobalize, "resting");
    watch.rests = kAlways;
    Quadratic problem = boxed();
    const Outcome outcome = solve(problem, {0.5, 0.5});
    expect_stuck(outcome, kRested);
    EXPECT_EQ(outcome.iterations, 2);
    EXPECT_TRUE(warnings.empty());
}

TEST_F(EngineTest, RestedLowered)
{
    options.set_string(Option::IpmBarrier, "shifting");
    options.set_string(Option::IpmGlobalize, "resting");
    watch.rests = kAlways;
    watch.lowerings = 1;
    Quadratic problem = boxed();
    const Outcome outcome = solve(problem, {0.5, 0.5});
    expect_stuck(outcome, kRested);
    EXPECT_EQ(outcome.iterations, 5);
    EXPECT_EQ(watch.lowerings, 0);
}

TEST_F(EngineTest, RestedRounded)
{
    options.set_string(Option::IpmBarrier, "shifting");
    options.set_string(Option::IpmGlobalize, "resting");
    watch.rests = kAlways;
    watch.lowerings = 1;
    Quadratic problem = inexact();
    Form form = Form::build(problem, lookup, timing);
    const Deadline deadline(lookup, env.clock(), env.interrupt());
    Engine engine(form,
                  roles_of(env.registry(), lookup, form, timing),
                  env.registry(),
                  lookup,
                  Stopping::Kkt,
                  slots_of(Stopping::Kkt),
                  deadline,
                  timing);
    Iterate from(form.counts(), Blocks(form).size());
    std::ranges::fill(from.x, 1.0);
    Doubting sure(0);
    const Resumed resumed = engine.resume(from, Monotone::kStart, {.first = 0}, sure);
    EXPECT_EQ(resumed.claim, Claim::Local);
    EXPECT_EQ(resumed.last, 2);
    EXPECT_EQ(watch.lowerings, 1);
}

TEST_F(EngineTest, RestedLoose)
{
    options.set_string(Option::IpmBarrier, "shifting");
    options.set_string(Option::IpmGlobalize, "resting");
    watch.rests = kAlways;
    Quadratic problem = below(1.0);
    const Outcome outcome = solve(problem, {1.0 + kMissed});
    expect_stuck(outcome, kRested);
    EXPECT_EQ(outcome.iterations, 5);
    ASSERT_EQ(messages.size(), 1U);
    EXPECT_EQ(messages[0].text, kMoved);
}

TEST_F(EngineTest, RestedInfeasible)
{
    options.set_string(Option::IpmGlobalize, "resting");
    watch.rests = 2;
    Quadratic problem = equality();
    expect_local(solve(problem, {0.0, 0.0}));
    EXPECT_TRUE(warnings.empty());
}

TEST_F(EngineTest, RestRestored)
{
    options.set_string(Option::IpmBarrier, "shifting");
    options.set_string(Option::IpmGlobalize, "resting");
    watch.rests = 2;
    Quadratic problem = opposed();
    const Outcome outcome = solve(problem, {0.0, 0.0});
    expect_local(outcome);
    EXPECT_EQ(outcome.iterations, 5);
    EXPECT_TRUE(warnings.empty());
}

TEST_F(EngineTest, RestResumed)
{
    options.set_string(Option::IpmBarrier, "shifting");
    options.set_string(Option::IpmGlobalize, "resting");
    watch.rests = kAlways;
    Quadratic problem = boxed();
    Form form = Form::build(problem, lookup, timing);
    const Deadline deadline(lookup, env.clock(), env.interrupt());
    Engine engine(form,
                  roles_of(env.registry(), lookup, form, timing),
                  env.registry(),
                  lookup,
                  Stopping::Kkt,
                  slots_of(Stopping::Kkt),
                  deadline,
                  timing);
    const Reals start{0.5, 0.5};
    const Outcome outcome = engine.run(start, 0, nullptr);
    EXPECT_EQ(outcome.iterations, 2);
    Witness never;
    EXPECT_EQ(engine.resume(outcome.iterate, Monotone::kStart, {.first = 0}, never).last, 2);
}

TEST_F(EngineTest, Progressing)
{
    options.set_string(Option::IpmBarrier, "shifting");
    options.set_string(Option::IpmGlobalize, "resting");
    options.set_int(Option::IterationLimit, 4);
    watch.silent = true;
    Quadratic problem = boxed();
    EXPECT_EQ(solve(problem, {0.5, 0.5}).report.status, TerminationStatus::IterationLimit);
    EXPECT_TRUE(warnings.empty());
}

TEST_F(EngineTest, RestRenewed)
{
    options.set_string(Option::IpmBarrier, "shifting");
    options.set_string(Option::IpmGlobalize, "resting");
    options.set_int(Option::IterationLimit, 6);
    Quadratic inner = boxed();
    for (const bool update : {true, false})
    {
        SCOPED_TRACE(update);
        watch = {.update = update, .rests = kAlways};
        Weighted problem(inner);
        problem.active = !update;
        EXPECT_EQ(solve(problem, {0.5, 0.5}).report.status, TerminationStatus::IterationLimit);
    }
    EXPECT_TRUE(warnings.empty());
}
