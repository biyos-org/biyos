#include "knapsack.hpp"

#include "core/numeric/identical.hpp"

#include <algorithm>
#include <cstddef>
#include <random>

namespace biyos::test
{

using tree::Bounds;
using tree::Box;
using tree::Branch;
using tree::Candidate;
using tree::Depths;
using tree::Evaluation;
using tree::Node;
using tree::Outcome;

namespace
{

constexpr unsigned kMostWeight = 20;
constexpr unsigned kMostValue = 30;

}

Knapsack knapsack_of(unsigned seed)
{
    std::mt19937 rng(seed);
    Knapsack knapsack{.weights = {}, .values = {}, .capacity = 0.0};
    unsigned total = 0;
    for (Index i = 0; i < kItems; ++i)
    {
        const auto weight = static_cast<unsigned>(1 + rng() % kMostWeight);
        total += weight;
        knapsack.weights.push_back(weight);
        knapsack.values.push_back(static_cast<Real>(1 + rng() % kMostValue));
    }
    knapsack.capacity = total / 2;
    return knapsack;
}

Real enumerated(const Knapsack &knapsack)
{
    Real best = 0.0;
    for (unsigned mask = 0; mask < (1U << kItems); ++mask)
    {
        Real weight = 0.0;
        Real value = 0.0;
        for (Index i = 0; i < kItems; ++i)
        {
            if ((mask >> i) & 1U)
            {
                weight += knapsack.weights[to_size(i)];
                value += knapsack.values[to_size(i)];
            }
        }
        if (weight <= knapsack.capacity)
        {
            best = (std::max)(best, value);
        }
    }
    return -best;
}

Greedy::Greedy(const Knapsack &knapsack, bool proved) : knapsack_(knapsack), proved_(proved)
{
    for (Index i = 0; i < kItems; ++i)
    {
        order_.push_back(i);
    }
    std::ranges::stable_sort(order_, [this](Index a, Index b) { return denser(a, b); });
}

Depths Greedy::depths(const Box &) const
{
    return {.choices = kItems, .reach = kItems};
}

Evaluation Greedy::evaluate(const Node &, const Box &box, Real)
{
    Real room = knapsack_.capacity;
    Real value = 0.0;
    for (Index i = 0; i < kItems; ++i)
    {
        if (identical(box.lower()[to_size(i)], 1.0))
        {
            room -= knapsack_.weights[to_size(i)];
            value += knapsack_.values[to_size(i)];
        }
    }
    if (room < 0.0)
    {
        return infeasible(proved_);
    }
    return relaxed(box, room, value);
}

void Greedy::accept(const Node &) {}

void Greedy::hold(const Node &) {}

std::span<const Branch> Greedy::split(const Node &, const Box &, const Bounds &)
{
    if (!fractional_)
    {
        return {};
    }
    return fork_.split(*fractional_, 0.0, 1.0);
}

bool Greedy::denser(Index a, Index b) const
{
    const Real ahead = knapsack_.values[to_size(a)] * knapsack_.weights[to_size(b)];
    const Real behind = knapsack_.values[to_size(b)] * knapsack_.weights[to_size(a)];
    return ahead > behind;
}

Evaluation Greedy::relaxed(const Box &box, Real room, Real value)
{
    fractional_.reset();
    Real fraction = 0.0;
    for (const Index i : order_)
    {
        const std::size_t at = to_size(i);
        if (identical(box.lower()[at], 1.0) || identical(box.upper()[at], 0.0))
        {
            continue;
        }
        if (knapsack_.weights[at] <= room)
        {
            room -= knapsack_.weights[at];
            value += knapsack_.values[at];
            continue;
        }
        if (room > 0.0)
        {
            fractional_ = i;
            fraction = knapsack_.values[at] * room / knapsack_.weights[at];
        }
        break;
    }
    const Candidate candidate{.objective = -value, .converged = !fractional_};
    return {.outcome = Outcome::Bounded,
            .bound = -(value + fraction),
            .proved = proved_,
            .candidate = candidate,
            .claimed = passing(candidate)};
}

}
