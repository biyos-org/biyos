#include "core/env/env.hpp"
#include "core/numbers.hpp"
#include "core/numeric/limits.hpp"
#include "core/numeric/tolerances.hpp"
#include "core/options/lookup.hpp"
#include "core/timing/deadline.hpp"
#include "core/timing/timer.hpp"
#include "linalg/dense/tile.hpp"
#include "linalg/factor/factor.hpp"
#include "linalg/sparse/columns.hpp"
#include "linalg/sparse/pattern.hpp"
#include "solver/bricks.hpp"
#include "solver/lp/ray.hpp"
#include "solver/nlp/bound.hpp"

#include <gtest/gtest.h>

#include <cstddef>
#include <memory>
#include <optional>
#include <span>
#include <utility>
#include <vector>

namespace
{

using biyos::Deadline;
using biyos::Env;
using biyos::Index;
using biyos::kTiniest;
using biyos::Lookup;
using biyos::Real;
using biyos::Timing;
using biyos::Tolerances;
using biyos::linalg::Columns;
using biyos::linalg::LinearSolver;
using biyos::linalg::Report;
using biyos::solver::nlp::Opening;
using biyos::solver::nlp::Openings;

using Reals = std::vector<Real>;
using Corrected = std::optional<Reals>;

constexpr Real kSmall = 1e-10;
constexpr Real kClose = 1e-9;
constexpr Index kMany = 64;

struct Ray
{
    Reals rows;
    Reals jacobian;
    std::vector<Opening> columns;
};

class Stub final : public LinearSolver
{
  public:
    explicit Stub(Report ending) : ending_(std::move(ending)) {}

    Capabilities capabilities() const noexcept override { return {}; }

  private:
    void do_analyse(const biyos::linalg::Pattern &,
                    const biyos::linalg::Hints &,
                    Report &,
                    Timing) override
    {
    }
    void do_factor(std::span<const Real>, Report &report, Timing, const Deadline *) override
    {
        report = ending_;
    }
    void do_solve(biyos::linalg::Part, biyos::linalg::Tile<Real>, Timing) override {}
    bool do_improve() override { return false; }

    Report ending_;
};

class Spy final : public LinearSolver
{
  public:
    explicit Spy(LinearSolver &inner) : inner_(inner) {}

    Capabilities capabilities() const noexcept override { return inner_.capabilities(); }

    Index delayed = 0;

  private:
    void do_analyse(const biyos::linalg::Pattern &pattern,
                    const biyos::linalg::Hints &hints,
                    Report &report,
                    Timing timing) override
    {
        report = inner_.analyse(pattern, hints, timing);
    }
    void do_factor(std::span<const Real> values,
                   Report &report,
                   Timing timing,
                   const Deadline *deadline) override
    {
        report = inner_.factor(values, timing, deadline);
        delayed = report.delayed;
    }
    void do_solve(biyos::linalg::Part, biyos::linalg::Tile<Real>, Timing) override {}
    bool do_improve() override { return false; }

    LinearSolver &inner_;
};

Columns filled(std::size_t height, std::size_t width)
{
    std::vector<biyos::Offset> starts{0};
    std::vector<Index> rows;
    for (std::size_t j = 0; j < width; ++j)
    {
        for (std::size_t i = 0; i < height; ++i)
        {
            rows.push_back(biyos::to_index(i));
        }
        starts.push_back(biyos::to_offset(rows.size()));
    }
    return {biyos::to_index(height), std::move(starts), std::move(rows)};
}

class CorrectedTest : public testing::Test
{
  protected:
    CorrectedTest() { biyos::solver::add_bricks(env_.registry(), env_.pool()); }

    Corrected corrected(const Ray &ray, LinearSolver &solver)
    {
        const std::size_t height = ray.rows.size();
        const Columns pattern = filled(height, ray.jacobian.size() / height);
        const Openings openings{
            .rows = ray.rows,
            .pattern = pattern,
            .jacobian = ray.jacobian,
            .columns = ray.columns,
        };
        biyos::TimingTree tree;
        const Timing timing{env_.stream(), tree};
        return biyos::solver::lp::corrected(openings, solver, tolerances_, deadline_, timing);
    }

    Corrected corrected(const Ray &ray)
    {
        return corrected(ray, *env_.registry().select<LinearSolver>(lookup_));
    }

    Env env_;
    Lookup lookup_{env_.options()};
    Tolerances tolerances_{lookup_};
    Deadline deadline_{lookup_, env_.clock(), env_.interrupt()};
};

const Ray kPair{
    .rows = {-1.0, 1.0},
    .jacobian = {1.0, 1.0, 1.0, 1.0},
    .columns = {{.column = 0, .excess = -kSmall}, {.column = 1, .excess = -kSmall}},
};

}

TEST_F(CorrectedTest, Least)
{
    const Ray ray{
        .rows = {10.0, -1.0, 0.0},
        .jacobian = {2.0, 1.0, 5.0},
        .columns = {{.column = 0, .excess = 401.0 * kSmall}},
    };
    const Corrected found = corrected(ray);
    ASSERT_TRUE(found);
    EXPECT_NEAR(((*found)[0] - 10.0) / kSmall, 200.0, 200.0 * 1e-4);
    EXPECT_NEAR(((*found)[1] + 1.0) / kSmall, 1.0, 1e-4);
    EXPECT_EQ((*found)[2], 0.0);
}

TEST_F(CorrectedTest, Dependent)
{
    const Corrected found = corrected(kPair);
    ASSERT_TRUE(found);
    EXPECT_NEAR(((*found)[0] + (*found)[1]) / -kSmall, 1.0, 1e-4);
    EXPECT_NEAR((*found)[0], -1.0, kClose);
    EXPECT_NEAR((*found)[1], 1.0, kClose);
}

TEST_F(CorrectedTest, Tall)
{
    Ray ray{.rows = {1.0, -2.0}, .jacobian = {}, .columns = {}};
    for (Index j = 0; j < kMany; ++j)
    {
        const Real slope = static_cast<Real>(j) / kMany;
        ray.jacobian.insert(ray.jacobian.end(), {1.0, slope});
        ray.columns.push_back({.column = j, .excess = kSmall * (1.0 + 3.0 * slope)});
    }
    const auto solver = env_.registry().select<LinearSolver>(lookup_);
    Spy spy(*solver);
    ASSERT_TRUE(corrected(ray, spy));
    EXPECT_EQ(spy.delayed, 0);
    const Corrected found = corrected(ray);
    ASSERT_TRUE(found);
    EXPECT_NEAR(((*found)[0] - 1.0) / kSmall, 1.0, 1e-4);
    EXPECT_NEAR(((*found)[1] + 2.0) / kSmall, 3.0, 1e-4);
}

TEST_F(CorrectedTest, Kept)
{
    Ray ray = kPair;
    ray.rows = {0.0, 1.0};
    ray.columns = {{.column = 0, .excess = -3.0}};
    EXPECT_EQ(corrected(ray), (Reals{0.0, 0.0}));
    ray.columns = {{.column = 0, .excess = 3.0}};
    const Corrected found = corrected(ray);
    ASSERT_TRUE(found);
    EXPECT_NEAR((*found)[1], 4.0, kClose);
}

TEST_F(CorrectedTest, Zero)
{
    for (const Real sign : {1.0, -1.0})
    {
        const Ray ray{
            .rows = {sign, sign},
            .jacobian = {1.0, 0.0},
            .columns = {{.column = 0, .excess = -sign}},
        };
        EXPECT_EQ(corrected(ray), (Reals{0.0, sign}));
    }
}

TEST_F(CorrectedTest, Released)
{
    Ray ray{
        .rows = {0.0, 1.0},
        .jacobian = {1.0, 0.0, 0.0, 1.0},
        .columns = {{.column = 0, .excess = 0.0}, {.column = 1, .excess = kSmall}},
    };
    const Corrected found = corrected(ray);
    ASSERT_TRUE(found);
    EXPECT_EQ((*found)[0], 0.0);
    EXPECT_NEAR(((*found)[1] - 1.0) / kSmall, 1.0, 1e-4);
    ray.columns[0].excess = kSmall;
    EXPECT_FALSE(corrected(ray));
}

TEST_F(CorrectedTest, Nothing)
{
    Ray ray = kPair;
    ray.columns.clear();
    EXPECT_FALSE(corrected(ray));
    EXPECT_FALSE(corrected({.rows = {kTiniest},
                            .jacobian = {kSmall},
                            .columns = {{.column = 0, .excess = kTiniest}}}));
}

TEST_F(CorrectedTest, Late)
{
    ASSERT_TRUE(corrected(kPair));
    env_.interrupt().request();
    EXPECT_FALSE(corrected(kPair));
}

TEST_F(CorrectedTest, Singular)
{
    Report none{};
    none.claim = Report::Claim::None;
    Stub silent(none);
    EXPECT_FALSE(corrected(kPair, silent));
    Report zero{};
    zero.claim = Report::Claim::Perturbed;
    zero.inertia.zero = 1;
    zero.zeros = {0};
    zero.rank = 3;
    Stub singular(zero);
    EXPECT_FALSE(corrected(kPair, singular));
}
