#include "chords.hpp"

#include "core/numbers.hpp"
#include "expr/analysis/curvature/shape.hpp"
#include "expr/analysis/intervals/interval.hpp"
#include "expr/graph/graph.hpp"
#include "expr/graph/node.hpp"
#include "operators.hpp"
#include "reference.hpp"
#include "sampling.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <ostream>
#include <span>
#include <string>
#include <vector>

namespace
{

using biyos::Curvature;
using biyos::Graph;
using biyos::Interval;
using biyos::Monotonicity;
using biyos::Offset;
using biyos::Operator;
using biyos::Real;
using biyos::to_size;
using biyos::test::Claims;
using biyos::test::Engine;
using biyos::test::Monotonicities;
using biyos::test::takes_condition;
using biyos::test::text;

using Values = std::vector<Real>;

struct Run
{
    Values values;
    Values sizes;
};

struct Term
{
    std::size_t child;
    Real weight;
};

using Terms = std::vector<Term>;

class Evaluator
{
  public:
    explicit Evaluator(const Graph &graph);
    Run run() const;
    void evaluate(const Values &point, Run &run) const;

  private:
    const Graph &graph_;
    std::vector<Terms> terms_;
    Values constants_;
};

using Runs = std::span<const Run>;

constexpr Real kReach = 1000.0;
constexpr Real kSlack = 0x1p-30;
constexpr Real kFloor = 0x1p-1000;
constexpr int kChords = 96;
constexpr int kPairs = 48;
constexpr int kReported = 5;
constexpr std::uint64_t kSeed = 20261111;

Real unit(Engine &engine)
{
    return static_cast<Real>(engine() >> 11) * 0x1p-53;
}

std::size_t pick(Engine &engine, std::size_t n)
{
    return static_cast<std::size_t>(engine() % n);
}

Real finite_lower(Interval box)
{
    return std::isfinite(box.lower()) ? box.lower() : (std::min)(box.upper(), 0.0) - kReach;
}

Real finite_upper(Interval box)
{
    return std::isfinite(box.upper()) ? box.upper() : (std::max)(box.lower(), 0.0) + kReach;
}

Real coordinate(Interval box, Engine &engine)
{
    const Real low = finite_lower(box);
    const Real high = finite_upper(box);
    switch (pick(engine, 4))
    {
    case 0:
        return low;
    case 1:
        return high;
    default:
        return std::clamp(low + (high - low) * unit(engine), low, high);
    }
}

bool is_empty(std::span<const Interval> box)
{
    return std::ranges::any_of(box, [](Interval interval) { return interval.is_empty(); });
}

void draw(std::span<const Interval> box, Engine &engine, Values &point)
{
    for (std::size_t k = 0; k < box.size(); ++k)
    {
        point[k] = coordinate(box[k], engine);
    }
}

void interpolate(std::span<const Interval> box,
                 const Values &x,
                 const Values &y,
                 Real theta,
                 Values &z)
{
    for (std::size_t k = 0; k < box.size(); ++k)
    {
        const Real inside = std::lerp(y[k], x[k], theta);
        z[k] = std::clamp(inside, finite_lower(box[k]), finite_upper(box[k]));
    }
}

bool unreal_below(const Terms &terms, const Values &values)
{
    for (const Term term : terms)
    {
        if (!std::isfinite(values[term.child]))
        {
            return true;
        }
    }
    return false;
}

Real size_of(const Terms &terms, Real constant, Real value, const Values &sizes)
{
    Real size = std::fabs(value) + std::fabs(constant);
    for (const Term term : terms)
    {
        size += term.weight * sizes[term.child];
    }
    return size;
}

Terms terms_of(const Graph &graph, Offset node)
{
    const std::span<const Offset> children = graph.children(node);
    const std::span<const Real> weights = graph.coefficients(node);
    Terms terms(children.size());
    for (std::size_t k = 0; k < children.size(); ++k)
    {
        terms[k] = {.child = to_size(children[k]),
                    .weight = weights.empty() ? 1.0 : std::fabs(weights[k])};
    }
    return terms;
}

Evaluator::Evaluator(const Graph &graph) : graph_(graph)
{
    for (Offset node = 0; node < graph.size(); ++node)
    {
        terms_.push_back(terms_of(graph, node));
        constants_.push_back(graph.op(node) == Operator::Sum ? graph.constant(node) : 0.0);
    }
}

Run Evaluator::run() const
{
    return {.values = Values(terms_.size()), .sizes = Values(terms_.size())};
}

void Evaluator::evaluate(const Values &point, Run &run) const
{
    biyos::test::evaluate(graph_, point, run.values);
    for (std::size_t node = 0; node < terms_.size(); ++node)
    {
        if (unreal_below(terms_[node], run.values))
        {
            run.values[node] = std::nan("");
        }
        run.sizes[node] = size_of(terms_[node], constants_[node], run.values[node], run.sizes);
    }
}

Real weight_of(const Values &x, const Values &y, const Values &z, Real theta)
{
    std::size_t widest = 0;
    for (std::size_t k = 1; k < x.size(); ++k)
    {
        if (std::fabs(x[k] - y[k]) > std::fabs(x[widest] - y[widest]))
        {
            widest = k;
        }
    }
    const Real span = x[widest] - y[widest];
    return std::fpclassify(span) == FP_ZERO ? theta : (z[widest] - y[widest]) / span;
}

Real scale_of(Offset node, Runs runs)
{
    Real scale = 0.0;
    for (const Run &run : runs)
    {
        scale += run.sizes[to_size(node)];
    }
    return scale;
}

}

std::string biyos::test::name_of(Curvature curvature)
{
    switch (curvature)
    {
    case Curvature::Unknown:
        return "unknown";
    case Curvature::Convex:
        return "convex";
    case Curvature::Concave:
        return "concave";
    case Curvature::Affine:
        return "affine";
    }
    return "invalid";
}

std::string biyos::test::name_of(Monotonicity monotonicity)
{
    switch (monotonicity)
    {
    case Monotonicity::Unknown:
        return "unknown";
    case Monotonicity::Nondecreasing:
        return "nondecreasing";
    case Monotonicity::Nonincreasing:
        return "nonincreasing";
    case Monotonicity::Constant:
        return "constant";
    }
    return "invalid";
}

void biyos::PrintTo(Curvature curvature, std::ostream *out)
{
    *out << biyos::test::name_of(curvature);
}

void biyos::PrintTo(Monotonicity monotonicity, std::ostream *out)
{
    *out << biyos::test::name_of(monotonicity);
}

namespace
{

using biyos::test::name_of;

std::string point_text(const Values &point)
{
    std::string message;
    for (const Real value : point)
    {
        message += " " + text(value);
    }
    return message;
}

void expect_chord(const Claims &claims, Offset node, Runs runs, Real theta, const Values &z)
{
    const Curvature claim = claims.curvatures[to_size(node)];
    const Real fx = runs[0].values[to_size(node)];
    const Real fy = runs[1].values[to_size(node)];
    const Real fz = runs[2].values[to_size(node)];
    if (claim == Curvature::Unknown || !std::isfinite(fx) || !std::isfinite(fy) ||
        !std::isfinite(fz))
    {
        return;
    }
    const Real chord = std::lerp(fy, fx, theta);
    const Real slack = kSlack * scale_of(node, runs) + kFloor;
    const bool above = fz > chord + slack;
    const bool below = fz < chord - slack;
    if (!(is_convex(claim) && above) && !(is_concave(claim) && below))
    {
        return;
    }
    if (claims.reported++ < kReported)
    {
        ADD_FAILURE() << "node " << node << " claimed " << name_of(claim) << ": f(z) = " << text(fz)
                      << " against the chord " << text(chord) << " at theta " << text(theta)
                      << ", f(x) = " << text(fx) << ", f(y) = " << text(fy) << ", z at"
                      << point_text(z);
    }
}

void expect_pair(const Monotonicities &claims,
                 std::size_t position,
                 Runs runs,
                 const Values &low,
                 const Values &high)
{
    const Offset root = claims.graph.size() - 1;
    const Real first = runs[0].values[to_size(root)];
    const Real last = runs[1].values[to_size(root)];
    if (!std::isfinite(first) || !std::isfinite(last))
    {
        return;
    }
    const Monotonicity claim = claims.monotonicities[position];
    const Real slack = kSlack * scale_of(root, runs) + kFloor;
    const bool fell = last < first - slack;
    const bool rose = last > first + slack;
    if (!(rises(claim) && fell) && !(falls(claim) && rose))
    {
        return;
    }
    if (claims.reported++ < kReported)
    {
        ADD_FAILURE() << "child " << position << " claimed " << name_of(claim) << ": "
                      << text(first) << " at" << point_text(low) << ", " << text(last) << " at"
                      << point_text(high);
    }
}

}

void biyos::test::expect_chords(const Claims &claims, Engine &engine)
{
    if (is_empty(claims.box))
    {
        return;
    }
    const Evaluator evaluator(claims.graph);
    std::array runs{evaluator.run(), evaluator.run(), evaluator.run()};
    Values x(claims.box.size());
    Values y(claims.box.size());
    Values z(claims.box.size());
    for (int round = 0; round < kChords; ++round)
    {
        draw(claims.box, engine, x);
        draw(claims.box, engine, y);
        const Real theta = pick(engine, 2) == 0 ? 0.5 : unit(engine);
        interpolate(claims.box, x, y, theta, z);
        const Real weight = weight_of(x, y, z, theta);
        evaluator.evaluate(x, runs[0]);
        evaluator.evaluate(y, runs[1]);
        evaluator.evaluate(z, runs[2]);
        for (Offset node = 0; node < claims.graph.size(); ++node)
        {
            expect_chord(claims, node, runs, weight, z);
        }
    }
}

void biyos::test::expect_monotonicities(const Monotonicities &claims, Engine &engine)
{
    if (is_empty(claims.box))
    {
        return;
    }
    const Graph &graph = claims.graph;
    const Offset root = graph.size() - 1;
    const std::span<const Offset> children = graph.children(root);
    const Evaluator evaluator(graph);
    std::array runs{evaluator.run(), evaluator.run()};
    Values base(claims.box.size());
    Values low(claims.box.size());
    Values high(claims.box.size());
    for (int round = 0; round < kPairs; ++round)
    {
        draw(claims.box, engine, base);
        for (std::size_t k = 0; k < claims.monotonicities.size(); ++k)
        {
            if (graph.op(children[k]) != Operator::Variable)
            {
                EXPECT_TRUE(takes_condition(graph.op(root), static_cast<int>(k)));
                continue;
            }
            const auto variable = static_cast<std::size_t>(graph.variable(children[k]));
            const Real first = coordinate(claims.box[variable], engine);
            const Real second = coordinate(claims.box[variable], engine);
            low = base;
            high = base;
            low[variable] = (std::min)(first, second);
            high[variable] = (std::max)(first, second);
            evaluator.evaluate(low, runs[0]);
            evaluator.evaluate(high, runs[1]);
            expect_pair(claims, k, runs, low, high);
        }
    }
}

void biyos::test::expect_root(const Graph &graph,
                              std::span<const Interval> box,
                              Curvature curvature,
                              std::span<const Monotonicity> monotonicities)
{
    std::vector<Curvature> curvatures(to_size(graph.size()), Curvature::Unknown);
    for (Offset node = 0; node < graph.size(); ++node)
    {
        const Operator op = graph.op(node);
        if (op == Operator::Variable || op == Operator::Constant)
        {
            curvatures[to_size(node)] = Curvature::Affine;
        }
    }
    curvatures.back() = curvature;
    Engine engine(kSeed);
    int reported = 0;
    expect_chords({.graph = graph, .box = box, .curvatures = curvatures, .reported = reported},
                  engine);
    expect_monotonicities(
        {.graph = graph, .box = box, .monotonicities = monotonicities, .reported = reported},
        engine);
}
