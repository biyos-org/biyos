#include "core/bricks/registry.hpp"
#include "core/numbers.hpp"
#include "core/numeric/tolerances.hpp"
#include "core/options/lookup.hpp"
#include "core/options/options.hpp"
#include "ipm/barrier/barrier.hpp"
#include "ipm/barrier/monotone.hpp"
#include "ipm/form/form.hpp"
#include "ipm/globalize/globalize.hpp"
#include "problems.hpp"
#include "quadratic.hpp"
#include "sinking.hpp"
#include "solving.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>
#include <functional>
#include <memory>
#include <optional>
#include <span>
#include <vector>

namespace
{

using biyos::kInfinity;
using biyos::Lookup;
using biyos::Option;
using biyos::Real;
using biyos::Stopping;
using biyos::Tolerances;
using biyos::ipm::Accepted;
using biyos::ipm::Barrier;
using biyos::ipm::Form;
using biyos::ipm::Globalization;
using biyos::ipm::Lengths;
using biyos::ipm::Monotone;
using biyos::ipm::Probe;
using biyos::ipm::Setup;
using biyos::ipm::Subproblem;
using biyos::ipm::Trial;
using biyos::test::Bound;
using biyos::test::Quadratic;
using biyos::test::ray_row;
using biyos::test::Row;
using biyos::test::Sinking;

constexpr Real kSteep = 1e8;
constexpr Real kPrice = 1e5;
constexpr Real kAsked = 5e-7;
constexpr Real kFall = 1e-9;
constexpr Real kRounding = 1e-6;
constexpr Real kHalf = 0.5;
constexpr std::size_t kOthers = 9;

struct Asked
{
    Real mu;
    Real owed;
    Real scale;
    bool fresh;
};

class Asking final : public Barrier
{
  public:
    explicit Asking(std::vector<Asked> &asked) : asked_(asked) {}

    Real start() const noexcept override { return Monotone::kStart; }

  private:
    Real do_update(Real mu, const Subproblem &subproblem, Probe &) override
    {
        asked_.push_back({.mu = mu,
                          .owed = kPrice * subproblem.primal,
                          .scale = subproblem.scale,
                          .fresh = fresh_});
        fresh_ = false;
        return kAsked;
    }
    void do_reset() noexcept override { fresh_ = true; }

    std::vector<Asked> &asked_;
    bool fresh_ = false;
};

class Halving final : public Globalization
{
  private:
    void do_prepare(const Setup &) override {}
    std::optional<Accepted> do_accept(Trial &, Lengths lengths, Real) override
    {
        lengths.primal *= kHalf;
        return Accepted{.lengths = lengths};
    }
    void do_reset() noexcept override {}
};

std::unique_ptr<Barrier> make_asking(std::vector<Asked> &asked, const Lookup &)
{
    return std::make_unique<Asking>(asked);
}

std::unique_ptr<Globalization> make_halving(const Lookup &)
{
    return std::make_unique<Halving>();
}

Quadratic steep(std::size_t equalities)
{
    std::vector<Bound> variables(1 + equalities, {.lower = -kInfinity, .upper = kInfinity});
    variables.front().lower = 0.0;
    std::vector<Real> cost(1 + equalities, 0.0);
    cost.front() = kSteep;
    std::vector<Row> rows;
    for (std::size_t i = 1; i <= equalities; ++i)
    {
        std::vector<Real> unit(1 + equalities, 0.0);
        unit[i] = 1.0;
        rows.push_back(
            {.function = {.linear = unit, .quadratic = {}}, .bound = {.lower = 1.0, .upper = 1.0}});
    }
    return {{.linear = cost, .quadratic = {}}, variables, rows};
}

class ShareTest : public biyos::test::Solving
{
  protected:
    void SetUp() override
    {
        Solving::SetUp();
        env.registry().add<Barrier>("asking", {}, std::bind_front(make_asking, std::ref(asked)));
        env.registry().add<Globalization>("halving", {}, make_halving);
    }

    std::span<const Asked> moved() const
    {
        const auto last = std::ranges::find(asked.rbegin(), asked.rend(), true, &Asked::fresh);
        return last == asked.rend() ? std::span<const Asked>()
                                    : std::span(last.base() - 1, asked.end());
    }

    std::vector<Asked> asked;
};

}

TEST_F(ShareTest, Terms)
{
    const Real total = kHalf * Tolerances(lookup).gap().relative;
    for (const std::size_t equalities : {0U, 1U, 3U})
    {
        SCOPED_TRACE(equalities);
        Quadratic problem = steep(equalities);
        Form form = form_of(problem);
        solve(form, Stopping::Auto);
        const Real share = total / static_cast<Real>(1 + equalities);
        EXPECT_NEAR(-kSteep * form.relaxed().x.lower[0], share, 1e-3 * share);
    }
}

TEST_F(ShareTest, Floored)
{
    options.set_string(Option::IpmBarrier, "asking");
    options.set_string(Option::IpmGlobalize, "halving");
    Quadratic problem = ray_row(kPrice, kOthers);
    solve(problem, Stopping::Auto);
    const std::span<const Asked> entries = moved();
    ASSERT_GT(entries.size(), 2U);
    EXPECT_GT(entries[1].owed, kAsked);
    for (std::size_t i = 0; i + 1 < entries.size(); ++i)
    {
        const Real owed = entries[i + 1].owed / kHalf;
        EXPECT_GE(entries[i].mu, (1.0 - kRounding) * owed);
    }
}

TEST_F(ShareTest, Released)
{
    options.set_string(Option::IpmBarrier, "asking");
    Sinking problem = ray_row<Sinking>(kPrice);
    problem.fall = kFall;
    solve(problem, Stopping::Auto);
    const std::span<const Asked> entries = moved();
    ASSERT_GT(entries.size(), 2U);
    for (const Asked &entry : entries.subspan(2))
    {
        EXPECT_GT(entry.owed, kAsked);
        EXPECT_EQ(entry.mu, kAsked);
    }
}

TEST_F(ShareTest, Unscaled)
{
    const auto scaled = [](const Asked &entry) { return entry.scale > 1.0; };
    options.set_string(Option::IpmBarrier, "asking");
    Quadratic problem = ray_row(kPrice);
    solve(problem, Stopping::Auto);
    const std::span<const Asked> entries = moved();
    ASSERT_FALSE(entries.empty());
    EXPECT_TRUE(std::ranges::any_of(asked, scaled));
    for (const Asked &entry : entries)
    {
        EXPECT_EQ(entry.scale, 1.0);
    }
}
