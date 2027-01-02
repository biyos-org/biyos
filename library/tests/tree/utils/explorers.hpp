#pragma once

#include "core/numbers.hpp"
#include "tree/domain.hpp"
#include "tree/search.hpp"
#include "tree/store.hpp"

#include <array>
#include <cstdint>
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
inline constexpr tree::Depths kFar{.choices = 64, .reach = 64};

tree::Evaluation bounded(Real bound, std::optional<tree::Candidate> candidate = std::nullopt);
tree::Evaluation estimated(Real bound, std::optional<tree::Candidate> candidate = std::nullopt);
tree::Evaluation infeasible(bool proved);
tree::Evaluation unresolved(std::optional<tree::Candidate> candidate = std::nullopt);
tree::Evaluation exact(tree::Evaluation evaluation, Real bound);
tree::Evaluation claimed(tree::Evaluation evaluation, Real objective);
std::optional<tree::Candidate> passing(std::optional<tree::Candidate> candidate);

class Fork
{
  public:
    std::span<const tree::Branch> split(Index column, Real upper, Real lower);

  private:
    std::array<tree::Change, 2> changes_{};
    std::array<tree::Branch, 2> branches_{};
};

struct Seen
{
    std::vector<std::uint64_t> visited;
    std::vector<Real> incumbents;
    std::vector<std::uint64_t> accepted;
    std::vector<std::uint64_t> held;
    std::vector<tree::Bounds> bounds;
};

class Scripted final : public tree::Explorer
{
  public:
    explicit Scripted(std::vector<Step> steps, tree::Depths depths = kFar);

    tree::Depths depths(const tree::Box &box) const override;
    tree::Evaluation evaluate(const tree::Node &node,
                              const tree::Box &box,
                              Real incumbent) override;
    void accept(const tree::Node &node) override;
    void hold(const tree::Node &node) override;
    std::span<const tree::Branch> split(const tree::Node &node,
                                        const tree::Box &box,
                                        const tree::Bounds &bounds) override;
    const Seen &seen() const noexcept;

  private:
    std::vector<Step> steps_;
    tree::Depths depths_;
    Seen seen_;
    std::array<tree::Change, 2> changes_{};
    std::array<tree::Branch, 2> branches_{};
};

class Halving final : public tree::Explorer
{
  public:
    Halving(Index depth, Real growth, std::optional<tree::Candidate> leaf = std::nullopt);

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
    Index depth_;
    Real growth_;
    std::optional<tree::Candidate> leaf_;
    Fork fork_;
};

}
