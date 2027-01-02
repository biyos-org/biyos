#include "linalg/factor/multifrontal.hpp"

#include "chain.hpp"
#include "core/env/env.hpp"
#include "core/env/pool.hpp"
#include "core/events/event.hpp"
#include "core/numbers.hpp"
#include "core/options/lookup.hpp"
#include "core/timing/deadline.hpp"
#include "core/timing/timer.hpp"
#include "entries.hpp"
#include "factors.hpp"
#include "harness.hpp"
#include "linalg/factor/factor.hpp"
#include "linalg/kernel/native.hpp"
#include "linalg/order/amd.hpp"
#include "linalg/pivot/pivot.hpp"
#include "linalg/pivot/threshold.hpp"
#include "linalg/scale/none.hpp"
#include "linalg/sparse/block.hpp"
#include "linalg/sparse/matrix.hpp"
#include "linalg/symbolic/merge.hpp"
#include "solutions.hpp"
#include "star.hpp"
#include "symbolic/costs.hpp"
#include "systems.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <random>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace
{

using biyos::Deadline;
using biyos::Env;
using biyos::Event;
using biyos::EventKind;
using biyos::EventLevel;
using biyos::Field;
using biyos::Index;
using biyos::Lookup;
using biyos::Pool;
using biyos::Real;
using biyos::Timing;
using biyos::TimingTree;
using biyos::linalg::Amd;
using biyos::linalg::Block;
using biyos::linalg::Inertia;
using biyos::linalg::Matrix;
using biyos::linalg::Multifrontal;
using biyos::linalg::Native;
using biyos::linalg::Part;
using biyos::linalg::Pivoting;
using biyos::linalg::Report;
using biyos::linalg::Target;
using biyos::linalg::Threads;
using biyos::linalg::Threshold;
using biyos::linalg::Unscaled;
using biyos::linalg::symbolic::Costs;
using biyos::test::assemble;
using biyos::test::chained;
using biyos::test::Entry;
using biyos::test::kUnmerged;
using biyos::test::Star;
using biyos::test::stars;
using biyos::test::stored_bits;

constexpr Pivoting::Settings kSettings{.u = 1e-3, .small = 2.2e-14, .delta = 1e-8};
constexpr std::size_t kPool = 8;
constexpr std::size_t kMany = 64;
constexpr int kPatience = 50;
constexpr std::size_t kRounds = 30;
constexpr Index kSides[] = {0, 0, 0, 2, 9};
constexpr std::size_t kThreads[] = {2, 4, 8};
constexpr Real kFourDigits = 1e-4;
constexpr Real kSevenDigits = 1e-7;
constexpr Costs kSolving{.front = 0, .block = 0, .addition = 0, .fill = 0, .solve = 100};
constexpr std::string_view kOver = "factor over its quota";
constexpr std::string_view kRefused = "weak pivots refused";

constexpr Star kDear{.leaves = 200, .border = 1, .pivot = 1e-4, .corner = 1.0};
constexpr Star kSmall{.leaves = 10, .border = 1, .pivot = 1e-4, .corner = 1.0};
constexpr Star kPoor{.leaves = 2, .border = 2, .pivot = 3e-8, .corner = 2.3e-8};
constexpr Star kLost{.leaves = 2, .border = 2, .pivot = 3e-8, .corner = 2e-9};
constexpr Star kTwins{.leaves = 2, .border = 2, .pivot = 3e-8, .corner = 0.0};
constexpr Star kTwice{.leaves = 2, .border = 2, .pivot = 5e-6, .corner = 3e-11};
constexpr Star kHidden{.leaves = 2, .border = 2, .pivot = 3e-8, .corner = 1e-9};
constexpr Star kFaint{.leaves = 2, .border = 2, .pivot = 3e-8, .corner = 2.3e-4};

Matrix dear()
{
    return stars(std::vector<Star>{kDear});
}

Matrix poor()
{
    return stars(std::vector<Star>{kDear, kPoor});
}

Matrix lost()
{
    return stars(std::vector<Star>{kDear, kLost});
}

Matrix hidden()
{
    return stars(std::vector<Star>{kDear, kHidden});
}

Matrix crowded()
{
    std::vector<Star> shapes(kMany, kLost);
    shapes.push_back(kDear);
    return stars(shapes);
}

Matrix faint()
{
    return stars(std::vector<Star>{kDear, kFaint});
}

Matrix easy()
{
    const Star plain{.leaves = kDear.leaves, .border = 1, .pivot = 1.0, .corner = 1.0};
    return stars(std::vector<Star>{plain, kFaint});
}

Matrix wide()
{
    return stars(std::vector<Star>(16, kDear));
}

Matrix calm()
{
    const Star plain{.leaves = 200, .border = 1, .pivot = 1.0, .corner = 1.0};
    const Star pair{.leaves = 2, .border = 2, .pivot = 1.0, .corner = 0.5};
    return stars(std::vector<Star>{plain, pair});
}

Matrix vast()
{
    const Real large = 1e302;
    const Real small = 1e295;
    const Index top = 3;
    std::vector<Entry> entries{{top, top, large}};
    for (Index leaf = 0; leaf < top; ++leaf)
    {
        entries.push_back({leaf, leaf, small});
        entries.push_back({top, leaf, large});
    }
    const Index hub = top + 1 + kDear.leaves;
    for (Index leaf = top + 1; leaf < hub; ++leaf)
    {
        entries.push_back({leaf, leaf, kDear.pivot});
        entries.push_back({hub, leaf, 1.0});
    }
    entries.push_back({hub, hub, kDear.corner});
    return assemble(hub + 1, std::move(entries));
}

Real distance(const Block &a, const Block &b)
{
    Real largest = 0.0;
    for (std::size_t k = 0; k < a.values().size(); ++k)
    {
        largest = (std::max)(largest, std::abs(a.values()[k] - b.values()[k]));
    }
    return largest;
}

class RefinedTest : public testing::Test
{
  protected:
    void SetUp() override
    {
        const auto add = [this](const Event &event) { events_.push_back(event); };
        env_.events().add_hook(EventKind::Message, EventLevel::Debug, add);
    }

    struct Build
    {
        std::size_t threads = 1;
        int seed = 0;
        Real u = kSettings.u;
        Costs costs = kUnmerged;
    };

    std::unique_ptr<Multifrontal> made(const Build &build)
    {
        Pivoting::Settings settings = kSettings;
        settings.u = build.u;
        return std::make_unique<Multifrontal>(
            Multifrontal::Bricks{.scaling = std::make_unique<Unscaled>(),
                                 .ordering = std::make_unique<Amd>(),
                                 .pivoting = std::make_unique<Threshold>(),
                                 .kernel = std::make_unique<Native>()},
            settings,
            biyos::linalg::symbolic::Settings{.costs = build.costs, .slack = 0.0},
            Threads{.pool = pool_, .count = build.threads, .grain = 1},
            build.seed);
    }

    std::unique_ptr<Multifrontal> analysed(const Matrix &a, bool refined)
    {
        return analysed(a, refined, Build{});
    }

    std::unique_ptr<Multifrontal> analysed(const Matrix &a, bool refined, const Build &build)
    {
        auto solver = made(build);
        solver->analyse(a.pattern(), {.refined = refined}, timing_);
        return solver;
    }

    Report factored(Multifrontal &solver, const Matrix &a)
    {
        return solver.factor(a.values(), timing_);
    }

    void expect_solved(Multifrontal &solver, const Matrix &a)
    {
        const Block x = biyos::test::sides(a.pattern().size(), 2);
        EXPECT_LT(distance(solved(solver, a, x), x), kFourDigits);
    }

    Block solved(Multifrontal &solver, const Matrix &a, const Block &x)
    {
        Block found = biyos::test::applied(a, x);
        solver.solve(Part::All, found, timing_);
        return found;
    }

    std::string field(std::string_view text, std::string_view name) const
    {
        const auto event = std::ranges::find(events_, text, &Event::text);
        if (event == events_.end())
        {
            return {};
        }
        const auto found = std::ranges::find(event->fields, name, &Field::name);
        return found == event->fields.end() ? std::string() : std::string(found->value);
    }

    void halt_at(std::string_view text)
    {
        const auto halt = [this, text](const Event &event)
        {
            if (event.text == text)
            {
                env_.interrupt().request();
            }
        };
        env_.events().add_hook(EventKind::Message, EventLevel::Debug, halt);
    }

    std::ptrdiff_t count(std::string_view text) const
    {
        return std::ranges::count(events_, text, &Event::text);
    }

    std::string decided()
    {
        std::string all;
        for (const Event &event : events_)
        {
            if (event.text != kOver && event.text != kRefused)
            {
                continue;
            }
            all += event.text;
            for (const Field &part : event.fields)
            {
                all += " " + part.name + "=" + part.value;
            }
            all += "\n";
        }
        events_.clear();
        return all;
    }

    Index served(Multifrontal &solver, const Matrix &a, Index sides)
    {
        const Index delayed = factored(solver, a).delayed;
        if (sides > 0)
        {
            solved(solver, a, biyos::test::sides(a.pattern().size(), sides));
        }
        return delayed;
    }

    template <class Question> std::vector<std::string> told(const Question &question)
    {
        const std::vector<Matrix> models{poor(), lost(), easy(), faint(), calm()};
        const auto solver = analysed(models.front(), true, {.costs = kSolving});
        std::mt19937 engine(5);
        std::vector<std::string> all;
        for (std::size_t k = 0; k < kRounds; ++k)
        {
            const Matrix &a = models[engine() % models.size()];
            const Index delayed = served(*solver, a, kSides[engine() % std::size(kSides)]);
            all.push_back(decided() + std::to_string(delayed));
            question(*solver, k);
            events_.clear();
        }
        return all;
    }

    Env env_;
    Pool pool_{kPool};
    TimingTree tree_;
    Timing timing_{env_.stream(), tree_};
    std::vector<Event> events_;
};

}

TEST_F(RefinedTest, Undelayed)
{
    const Matrix a = dear();
    const auto solver = analysed(a, true);
    const Report report = factored(*solver, a);
    EXPECT_EQ(report.claim, Report::Claim::Perturbed);
    EXPECT_EQ(report.perturbed, 0);
    EXPECT_EQ(report.delayed, 0);
    EXPECT_EQ(report.inertia, (Inertia{.positive = 200, .negative = 1, .zero = 0}));
    expect_solved(*solver, a);
    EXPECT_GT(factored(*analysed(a, false), a).delayed, 0);
}

TEST_F(RefinedTest, Raised)
{
    const Matrix a = poor();
    const auto solver = analysed(a, true);
    const Report report = factored(*solver, a);
    EXPECT_GT(report.delayed, 0);
    EXPECT_LE(report.delayed, kPoor.leaves + kPoor.border);
    EXPECT_EQ(report.inertia, (Inertia{.positive = 203, .negative = 2, .zero = 0}));
    EXPECT_EQ(count(kRefused), 1);
    expect_solved(*solver, a);
}

TEST_F(RefinedTest, Beyond)
{
    const Matrix a = crowded();
    const auto solver = analysed(a, true);
    const auto strict = analysed(a, false);
    factored(*solver, a);
    factored(*strict, a);
    EXPECT_EQ(stored_bits(solver->factors()), stored_bits(strict->factors()));
    EXPECT_EQ(count(kRefused), 1);
}

TEST_F(RefinedTest, Corrected)
{
    for (const Real corner : {2.3e-6, 2.3e-4, 2.3e-3})
    {
        const Star faint{.leaves = 2, .border = 2, .pivot = 3e-8, .corner = corner};
        const Matrix a = stars(std::vector<Star>{kDear, faint});
        const auto solver = analysed(a, true);
        EXPECT_EQ(factored(*solver, a).delayed, 0);
        const Block x = biyos::test::sides(a.pattern().size(), 2);
        const Block plain = solved(*solver, a, x);
        solver->aim(Target::Other);
        const Block corrected = solved(*solver, a, x);
        EXPECT_GT(distance(plain, x), kSevenDigits);
        EXPECT_LT(distance(corrected, x), kSevenDigits);
    }
}

TEST_F(RefinedTest, Uncorrected)
{
    const Matrix trusted = faint();
    const Matrix hidden = stars(std::vector<Star>{kDear, kHidden});
    const Block x = biyos::test::sides(trusted.pattern().size(), 1);
    const auto solver = analysed(trusted, true);
    const auto strict = analysed(trusted, false);
    factored(*solver, trusted);
    const Block plain = solved(*solver, trusted, x);
    solver->aim(Target::Other);
    EXPECT_GT(distance(solved(*solver, trusted, x), plain), 0.0);
    factored(*solver, hidden);
    EXPECT_EQ(count(kRefused), 1);
    factored(*strict, hidden);
    EXPECT_EQ(distance(solved(*solver, hidden, x), solved(*strict, hidden, x)), 0.0);
}

TEST_F(RefinedTest, Singular)
{
    const Matrix a = stars(std::vector<Star>{kDear, kTwins});
    const auto solver = analysed(a, true);
    const Report report = factored(*solver, a);
    EXPECT_EQ(report.claim, Report::Claim::Perturbed);
    EXPECT_EQ(report.inertia, factored(*analysed(a, false), a).inertia);
    EXPECT_EQ(report.inertia.zero, 1);
    EXPECT_EQ(report.delayed, 0);
    EXPECT_EQ(count(kRefused), 0);
}

TEST_F(RefinedTest, Regular)
{
    const Matrix singular = stars(std::vector<Star>{kDear, kTwins});
    const Matrix regular = stars(std::vector<Star>{kDear, kPoor});
    const auto solver = analysed(singular, true);
    EXPECT_EQ(factored(*solver, singular).inertia.zero, 1);
    EXPECT_EQ(factored(*solver, regular).inertia.zero, 0);
    expect_solved(*solver, regular);
}

TEST_F(RefinedTest, Hidden)
{
    const Matrix a = stars(std::vector<Star>{kDear, kHidden});
    const auto solver = analysed(a, true);
    const auto strict = analysed(a, false);
    const Report report = factored(*solver, a);
    EXPECT_EQ(report.claim, Report::Claim::Exact);
    EXPECT_EQ(report.inertia, factored(*strict, a).inertia);
    EXPECT_EQ(report.inertia.zero, 0);
    EXPECT_EQ(stored_bits(solver->factors()), stored_bits(strict->factors()));
    EXPECT_EQ(count(kRefused), 1);
}

TEST_F(RefinedTest, Kept)
{
    const Matrix a = stars(std::vector<Star>(kMany, kSmall));
    const auto solver = analysed(a, true);
    factored(*solver, a);
    const std::vector<std::uint64_t> first = stored_bits(solver->factors());
    factored(*solver, a);
    EXPECT_EQ(stored_bits(solver->factors()), first);
    EXPECT_EQ(count(kOver), 1);
    solver->analyse(a.pattern(), {.refined = true}, timing_);
    factored(*solver, a);
    EXPECT_EQ(count(kOver), 2);
}

TEST_F(RefinedTest, Dear)
{
    std::vector<Star> shapes(kMany, kSmall);
    shapes.push_back(kHidden);
    const Matrix a = stars(shapes);
    const auto solver = analysed(a, true);
    factored(*solver, a);
    factored(*solver, a);
    EXPECT_EQ(count(kOver), 1);
    EXPECT_EQ(count(kRefused), 2);
}

TEST_F(RefinedTest, Returned)
{
    const Matrix a = poor();
    const auto solver = analysed(a, true);
    factored(*solver, a);
    const std::string first = field(kOver, "quota");
    events_.clear();
    int climbs = 0;
    while (count(kOver) == 0 && climbs < kPatience)
    {
        factored(*solver, a);
        ++climbs;
    }
    EXPECT_LT(climbs, kPatience);
    EXPECT_GT(std::stoll(field(kOver, "quota")), std::stoll(first));
    factored(*solver, calm());
    const auto strict = analysed(calm(), false);
    factored(*strict, calm());
    EXPECT_EQ(stored_bits(solver->factors()), stored_bits(strict->factors()));
}

TEST_F(RefinedTest, Easy)
{
    const Matrix a = easy();
    const Block x = biyos::test::sides(a.pattern().size(), 1);
    const auto solver = analysed(a, true, {.costs = kSolving});
    solver->aim(Target::Other);
    EXPECT_EQ(factored(*solver, faint()).delayed, 0);
    int climbs = 0;
    while (factored(*solver, a).delayed == 0 && climbs < kPatience)
    {
        solved(*solver, a, x);
        ++climbs;
    }
    EXPECT_GT(climbs, 0);
    EXPECT_LT(climbs, kPatience);
    factored(*solver, a);
    EXPECT_GT(factored(*solver, a).delayed, 0);
}

TEST_F(RefinedTest, Served)
{
    const Matrix a = easy();
    const Block many = biyos::test::sides(a.pattern().size(), 10);
    const Block few = biyos::test::sides(a.pattern().size(), 2);
    const auto solver = analysed(a, true, {.costs = kSolving});
    solver->aim(Target::Other);
    EXPECT_GT(factored(*solver, a).delayed, 0);
    solved(*solver, a, many);
    EXPECT_EQ(factored(*solver, faint()).delayed, 0);
    solved(*solver, faint(), few);
    int climbs = 0;
    while (factored(*solver, a).delayed == 0 && climbs < kPatience)
    {
        solved(*solver, a, few);
        ++climbs;
    }
    EXPECT_LT(climbs, kPatience);
}

TEST_F(RefinedTest, Recalled)
{
    const std::vector<Matrix> models{faint(), lost(), poor(), hidden(), calm(), easy()};
    const auto none = [](Multifrontal &, std::size_t) {};
    const auto ask = [&](Multifrontal &solver, std::size_t k)
    {
        served(solver, models[k % models.size()], k % 3 == 0 ? 0 : 2);
        served(solver, models[(5 * k + 1) % models.size()], k % 2 == 0 ? 0 : 10);
    };
    const auto aside = [&](Multifrontal &solver, std::size_t k)
    {
        solver.remember();
        ask(solver, k);
        solver.recall();
    };
    const std::vector<std::string> alone = told(none);
    EXPECT_NE(told(ask), alone);
    EXPECT_EQ(told(aside), alone);
}

TEST_F(RefinedTest, Regained)
{
    const Matrix a = stars(std::vector<Star>{kDear, kTwice});
    const auto solver = analysed(a, true);
    factored(*solver, a);
    EXPECT_EQ(count(kRefused), 2);
    solver->remember();
    factored(*solver, faint());
    solver->recall();
    events_.clear();
    for (int k = 0; count(kRefused) == 0 && k < kPatience; ++k)
    {
        factored(*solver, a);
    }
    EXPECT_EQ(count(kRefused), 1);
}

TEST_F(RefinedTest, Checked)
{
    const Matrix a = easy();
    const auto solver = analysed(a, true, {.costs = kSolving});
    EXPECT_EQ(factored(*solver, faint()).delayed, 0);
    int climbs = 0;
    while (factored(*solver, a).delayed == 0 && climbs < kPatience)
    {
        ++climbs;
    }
    EXPECT_LT(climbs, kPatience);
}

TEST_F(RefinedTest, Chained)
{
    const Matrix a = chained({.stages = 10, .width = 40, .pivot = kSevenDigits});
    const Block x = biyos::test::sides(a.pattern().size(), 9);
    const auto solver = analysed(a, true, {.costs = {}});
    solver->aim(Target::Other);
    int climbs = 0;
    for (int k = 0; k < kPatience; ++k)
    {
        climbs += factored(*solver, a).claim == Report::Claim::Perturbed ? 1 : 0;
        solved(*solver, a, x);
    }
    EXPECT_GT(climbs, 0);
    EXPECT_LT(climbs, kPatience / 4);
}

TEST_F(RefinedTest, Closed)
{
    const Matrix a = dear();
    const Build build{.u = 1e-8};
    const auto solver = analysed(a, true, build);
    const auto strict = analysed(a, false, build);
    for (int k = 0; k < 2; ++k)
    {
        EXPECT_EQ(factored(*solver, a).claim, Report::Claim::Exact);
    }
    factored(*strict, a);
    EXPECT_EQ(stored_bits(solver->factors()), stored_bits(strict->factors()));
    EXPECT_EQ(count(kOver), 0);
}

TEST_F(RefinedTest, Overflow)
{
    const Matrix a = vast();
    const auto solver = analysed(a, true);
    const Report report = factored(*solver, a);
    EXPECT_EQ(field(kRefused, "drift"), "none");
    EXPECT_EQ(count(kRefused), 1);
    EXPECT_EQ(report.inertia, factored(*analysed(a, false), a).inertia);
}

TEST_F(RefinedTest, Seeded)
{
    const Matrix a = stars(std::vector<Star>{kDear, kLost});
    std::vector<std::string> drifts;
    for (const int seed : {0, 0, 1})
    {
        events_.clear();
        factored(*analysed(a, true, {.seed = seed}), a);
        drifts.push_back(field(kRefused, "drift"));
    }
    EXPECT_EQ(drifts[0], drifts[1]);
    EXPECT_NE(drifts[0], drifts[2]);
}

TEST_F(RefinedTest, Cheap)
{
    std::size_t cheap = 0;
    for (const biyos::test::System &system : biyos::test::mixed_systems())
    {
        const Matrix &a = system.matrix;
        const auto solver = analysed(a, true);
        const auto strict = analysed(a, false);
        events_.clear();
        const Report report = factored(*solver, a);
        EXPECT_EQ(report.inertia, factored(*strict, a).inertia);
        if (count(kOver) == 0)
        {
            ++cheap;
            EXPECT_EQ(stored_bits(solver->factors()), stored_bits(strict->factors()));
        }
    }
    EXPECT_GT(cheap, 0U);
}

TEST_F(RefinedTest, Threaded)
{
    const Matrix a = wide();
    const auto one = analysed(a, true);
    EXPECT_EQ(factored(*one, a).delayed, 0);
    for (const std::size_t threads : kThreads)
    {
        const auto many = analysed(a, true, {.threads = threads});
        factored(*many, a);
        EXPECT_EQ(stored_bits(many->factors()), stored_bits(one->factors()));
    }
}

TEST_F(RefinedTest, Resumed)
{
    const Matrix a = calm();
    const Block x = biyos::test::sides(a.pattern().size(), 12);
    const Deadline deadline(Lookup(env_.options()), env_.clock(), env_.interrupt());
    env_.interrupt().request();
    std::vector<std::string> growths;
    for (const bool interrupted : {false, true})
    {
        const auto solver = analysed(a, true, {.costs = kSolving});
        factored(*solver, a);
        solved(*solver, a, x);
        if (interrupted)
        {
            solver->factor(a.values(), timing_, &deadline);
        }
        events_.clear();
        factored(*solver, faint());
        growths.push_back(field(kOver, "growth"));
    }
    EXPECT_FALSE(growths.front().empty());
    EXPECT_EQ(growths.front(), growths.back());
}

TEST_F(RefinedTest, Interrupted)
{
    const Matrix a = dear();
    const auto solver = analysed(a, true);
    const Deadline deadline(Lookup(env_.options()), env_.clock(), env_.interrupt());
    factored(*solver, a);
    EXPECT_EQ(factored(*solver, a).claim, Report::Claim::Perturbed);
    events_.clear();
    env_.interrupt().request();
    EXPECT_EQ(solver->factor(a.values(), timing_, &deadline).claim, Report::Claim::None);
    EXPECT_EQ(count(kRefused), 0);
}

TEST_F(RefinedTest, Halted)
{
    const Matrix a = crowded();
    const auto solver = analysed(a, true);
    const Deadline deadline(Lookup(env_.options()), env_.clock(), env_.interrupt());
    halt_at(kRefused);
    EXPECT_EQ(solver->factor(a.values(), timing_, &deadline).claim, Report::Claim::None);
    EXPECT_EQ(count(kRefused), 1);
    events_.clear();
    factored(*solver, a);
    EXPECT_EQ(count(kOver), 0);
}
