#pragma once

#include "core/numbers.hpp"
#include "explorers.hpp"
#include "tree/domain.hpp"
#include "tree/search.hpp"
#include "tree/store.hpp"

#include <optional>
#include <span>
#include <vector>

namespace biyos::test
{

inline constexpr Index kItems = 12;

struct Knapsack
{
    std::vector<Real> weights;
    std::vector<Real> values;
    Real capacity;
};

Knapsack knapsack_of(unsigned seed);
Real enumerated(const Knapsack &knapsack);

class Greedy final : public tree::Explorer
{
  public:
    Greedy(const Knapsack &knapsack, bool proved);

    tree::Depths depths(const tree::Box &box) const override;
    tree::Evaluation evaluate(const tree::Node &node,
                              const tree::Box &box,
                              Real incumbent) override;
    void accept(const tree::Node &node) override;
    void hold(const tree::Node &node) override;
    std::span<const tree::Branch> split(const tree::Node &node,
                                        const tree::Box &box,
                                        const tree::Bounds &bounds) override;

  private:
    bool denser(Index a, Index b) const;
    tree::Evaluation relaxed(const tree::Box &box, Real room, Real value);

    const Knapsack &knapsack_;
    bool proved_;
    std::vector<Index> order_;
    std::optional<Index> fractional_;
    Fork fork_;
};

}
