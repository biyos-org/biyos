#pragma once

#include "core/numbers.hpp"
#include "tree/domain.hpp"
#include "tree/search.hpp"
#include "tree/store.hpp"

#include <array>
#include <optional>
#include <span>
#include <vector>

namespace biyos::test
{

struct Step
{
    tree::Evaluation evaluation;
    Index children;
};

inline constexpr tree::Candidate kFound{.objective = 10.0, .converged = true};

tree::Evaluation bounded(Real bound, std::optional<tree::Candidate> candidate = std::nullopt);
tree::Evaluation estimated(Real bound, std::optional<tree::Candidate> candidate = std::nullopt);
tree::Evaluation infeasible(bool proved);
tree::Evaluation unresolved(std::optional<tree::Candidate> candidate = std::nullopt);

class Fork
{
  public:
    std::span<const tree::Branch> split(Index column, Real upper, Real lower);

  private:
    std::array<tree::Change, 2> changes_{};
    std::array<tree::Branch, 2> branches_{};
};

class Scripted final : public tree::Explorer
{
  public:
    explicit Scripted(std::vector<Step> steps);

    tree::Evaluation evaluate(const tree::Node &node, const tree::Box &box) override;
    std::span<const tree::Branch> split(const tree::Node &node, const tree::Box &box) override;

  private:
    std::vector<Step> steps_;
    std::array<tree::Change, 2> changes_{};
    std::array<tree::Branch, 2> branches_{};
};

class Halving final : public tree::Explorer
{
  public:
    Halving(Index depth, Real growth);

    tree::Evaluation evaluate(const tree::Node &node, const tree::Box &box) override;
    std::span<const tree::Branch> split(const tree::Node &node, const tree::Box &box) override;

  private:
    Index depth_;
    Real growth_;
    Fork fork_;
};

}
