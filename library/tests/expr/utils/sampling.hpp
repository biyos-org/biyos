#pragma once

#include "core/numbers.hpp"
#include "core/numeric/tolerances.hpp"
#include "expr/analysis/intervals/interval.hpp"
#include "expr/graph/graph.hpp"
#include "expr/graph/node.hpp"
#include "random.hpp"

#include <array>
#include <cstddef>
#include <span>
#include <string>
#include <vector>

namespace biyos::test
{

constexpr std::size_t kDimension = 3;

using Point = std::array<Real, kDimension>;
using Box = std::array<Interval, kDimension>;

struct Parameters
{
    Real constant;
    Point weights;
    Real exponent;
};

struct Check
{
    const Graph &graph;
    std::span<const Interval> box;
    std::span<const Interval> nodes;
    int &reported;
};

std::vector<int> sampled_codes();
Parameters parameters_of(Operator op, Engine &engine);
Graph operator_graph(Operator op, const Parameters &parameters);
Box box_of(Engine &engine);
std::vector<Point> samples_of(std::span<const Interval> box, Engine &engine);
std::vector<Interval> enclosures(const Graph &graph, std::span<const Interval> box);
std::vector<Interval> enclosures(const Graph &graph,
                                 std::span<const Interval> box,
                                 const Tolerances &tolerances);
void expect_sampled(const Check &check, Engine &engine);
std::string text(Real value);

}
