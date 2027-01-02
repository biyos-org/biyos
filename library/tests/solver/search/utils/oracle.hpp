#pragma once

#include "core/numbers.hpp"
#include "core/numeric/tolerances.hpp"
#include "mixed.hpp"
#include "random.hpp"
#include "rig.hpp"
#include "tree/domain.hpp"
#include "tree/search.hpp"
#include "tree/store.hpp"

#include <map>
#include <span>
#include <vector>

namespace biyos::test
{

struct Visit
{
    std::vector<Real> lower;
    std::vector<Real> upper;
    tree::Evaluation evaluation;
};

class Recorder final : public tree::Explorer
{
  public:
    explicit Recorder(tree::Explorer &explorer);

    tree::Depths depths(const tree::Box &box) const override;
    tree::Evaluation evaluate(const tree::Node &node,
                              const tree::Box &box,
                              Real incumbent) override;
    void accept(const tree::Node &node) override;
    void hold(const tree::Node &node) override;
    std::span<const tree::Branch> split(const tree::Node &node,
                                        const tree::Box &box,
                                        const tree::Bounds &bounds) override;

    std::vector<Visit> visits;

  private:
    tree::Explorer &explorer_;
};

class Oracle
{
  public:
    Oracle(const Mixed &mixed, const Setup &setup);

    Real best(std::span<const Real> lower, std::span<const Real> upper);
    Real floor(std::span<const Real> lower, std::span<const Real> upper);

  private:
    struct Leaf
    {
        Real best;
        Real floor;
    };

    Leaf solved(std::span<const Real> lower, std::span<const Real> upper);
    Leaf enumerated(std::vector<Real> &lower, std::vector<Real> &upper, std::size_t column);
    Leaf whole(std::span<const Real> lower, std::span<const Real> upper);

    Rig reference_;
    std::map<std::vector<Real>, Leaf> known_;
};

Mixed drawn(Engine &engine);
void add_equality(Engine &engine, Mixed &mixed);
void add_free(Engine &engine, Mixed &mixed);
void add_curves(Engine &engine, Mixed &mixed);
void expect_feasible(const Tolerances &tolerances, const Mixed &mixed, std::span<const Real> x);
void expect_accepted(Rig &rig, const Mixed &mixed, std::span<const Real> x, Real found);

}
