#include "linalg/factor/multifrontal.hpp"

#include "core/env/env.hpp"
#include "core/env/error.hpp"
#include "core/env/pool.hpp"
#include "core/events/event.hpp"
#include "core/numbers.hpp"
#include "core/numeric/identical.hpp"
#include "core/numeric/tolerances.hpp"
#include "core/options/lookup.hpp"
#include "core/options/options.hpp"
#include "core/options/table.hpp"
#include "core/timing/deadline.hpp"
#include "core/timing/timer.hpp"
#include "draws.hpp"
#include "entries.hpp"
#include "environment.hpp"
#include "factors.hpp"
#include "graphs.hpp"
#include "harness.hpp"
#include "linalg/factor/factor.hpp"
#include "linalg/kernel/blas.hpp"
#include "linalg/kernel/kernel.hpp"
#include "linalg/kernel/native.hpp"
#include "linalg/kernel/tiled.hpp"
#include "linalg/numeric/split.hpp"
#include "linalg/order/amd.hpp"
#include "linalg/order/natural.hpp"
#include "linalg/pivot/pivot.hpp"
#include "linalg/pivot/quasidefinite.hpp"
#include "linalg/pivot/threshold.hpp"
#include "linalg/scale/none.hpp"
#include "linalg/scale/ruiz.hpp"
#include "linalg/shelves/shelves.hpp"
#include "linalg/sparse/block.hpp"
#include "linalg/sparse/matrix.hpp"
#include "linalg/sparse/norms.hpp"
#include "linalg/sparse/pattern.hpp"
#include "linalg/symbolic/assembly.hpp"
#include "linalg/symbolic/flops.hpp"
#include "linalg/symbolic/merge.hpp"
#include "refusal.hpp"
#include "scalings.hpp"
#include "solutions.hpp"
#include "spy.hpp"
#include "symbolic/costs.hpp"
#include "systems.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace
{

using biyos::Deadline;
using biyos::Env;
using biyos::ErrorKind;
using biyos::Event;
using biyos::EventKind;
using biyos::EventLevel;
using biyos::identical;
using biyos::Index;
using biyos::Lookup;
using biyos::Offset;
using biyos::Option;
using biyos::Pool;
using biyos::Real;
using biyos::Timing;
using biyos::TimingTree;
using biyos::to_size;
using biyos::Tolerances;
using biyos::linalg::Amd;
using biyos::linalg::Blas;
using biyos::linalg::Block;
using biyos::linalg::Elimination;
using biyos::linalg::Front;
using biyos::linalg::Hints;
using biyos::linalg::Inertia;
using biyos::linalg::Kernel;
using biyos::linalg::kWide;
using biyos::linalg::LinearSolver;
using biyos::linalg::Matrix;
using biyos::linalg::Multifrontal;
using biyos::linalg::Native;
using biyos::linalg::Natural;
using biyos::linalg::Norms;
using biyos::linalg::Ordering;
using biyos::linalg::Part;
using biyos::linalg::Pattern;
using biyos::linalg::Pivoting;
using biyos::linalg::Quasidefinite;
using biyos::linalg::Report;
using biyos::linalg::Ruiz;
using biyos::linalg::Scaling;
using biyos::linalg::Signs;
using biyos::linalg::Threads;
using biyos::linalg::Threshold;
using biyos::linalg::Unscaled;
using biyos::linalg::numeric::kGrain;
using biyos::linalg::symbolic::Costs;
using biyos::linalg::symbolic::flops_of;
using biyos::linalg::symbolic::Node;
using biyos::linalg::symbolic::Settings;
using biyos::test::applied;
using biyos::test::assemble;
using biyos::test::badly_scaled;
using biyos::test::bits_of;
using biyos::test::column_of;
using biyos::test::dependent;
using biyos::test::dyadic;
using biyos::test::Engine;
using biyos::test::Entry;
using biyos::test::expect_close;
using biyos::test::failure;
using biyos::test::kCosts;
using biyos::test::kMild;
using biyos::test::kSettings;
using biyos::test::kSides;
using biyos::test::kUnmerged;
using biyos::test::linalg_env;
using biyos::test::mixed_systems;
using biyos::test::refusal;
using biyos::test::restored;
using biyos::test::scaled;
using biyos::test::scattered;
using biyos::test::sides;
using biyos::test::SignList;
using biyos::test::Spy;
using biyos::test::stored_bits;
using biyos::test::stored_indices;
using biyos::test::System;

constexpr Real kLarge = 0x1p1023;
constexpr Real kStrict = 0.5;
constexpr Real kLoose = 0.01;
constexpr Real kRuizTol = 1e-2;
constexpr Real kRoundoff = 1e-8;
constexpr Real kPivotZero = 100.0 * std::numeric_limits<Real>::epsilon();
constexpr int kSweeps = 20;
constexpr Index kWidth = 6;
constexpr int kSeed = 0;
constexpr Index kTail = 60;
constexpr Index kDelays = 4;
constexpr std::size_t kStackField = 2;
constexpr std::size_t kHeldField = 3;
constexpr std::size_t kPool = 8;
constexpr std::size_t kThreads[] = {2, 8};
constexpr Index kBranches = 64;
constexpr Index kBlock = 40;
constexpr Index kBroad = 300;
constexpr Index kTrunk = 100;
constexpr Index kStout = 128;
constexpr Offset kWhole = (std::numeric_limits<Offset>::max)();
constexpr Index kTwigs = 8;
constexpr Index kStem = 2;
constexpr Index kSpokes = 8;
constexpr Index kHub = 8;
constexpr Index kSpoke = 5;
constexpr Offset kFine = 100;
constexpr Offset kSlices = 5;
constexpr std::uint64_t kGraphSeed = 7;
constexpr std::uint64_t kDrawSeed = 11;
constexpr Index kScattered = 3000;
constexpr Index kHoled = 658;
constexpr Index kShort = 8;
constexpr Index kLong = 128;
constexpr Real kRoomy = 5.0;
constexpr std::string_view kRegrown = "factor storage regrown";
constexpr std::string_view kWidened = "solve workspace regrown";

class Silent final : public Pivoting
{
  public:
    Capabilities capabilities() const noexcept override
    {
        return {.delays = true, .perturbs = false};
    }

    void prepare(Index) override {}

    std::unique_ptr<Pivoting> fresh() const override { return std::make_unique<Silent>(); }

  private:
    Elimination do_eliminate(Kernel &, Front, Signs, const Pivoting::Settings &) override
    {
        return {};
    }
};

struct Recipe
{
    bool quasidefinite = false;
    bool silent = false;
    bool ruiz = false;
    bool amd = true;
    Costs costs{};
    Real slack = 0.2;
    Real u = kSettings.u;
    Real small = kSettings.small;
    Offset grain = kGrain;
    std::size_t threads = 1;
};

std::unique_ptr<Scaling> scaling_of(const Recipe &recipe, Pool &pool)
{
    if (recipe.ruiz)
    {
        return std::make_unique<Ruiz>(kSweeps, kRuizTol, Norms(pool, recipe.threads));
    }
    return std::make_unique<Unscaled>();
}

std::unique_ptr<Ordering> ordering_of(const Recipe &recipe)
{
    if (recipe.amd)
    {
        return std::make_unique<Amd>();
    }
    return std::make_unique<Natural>();
}

std::unique_ptr<Pivoting> pivoting_of(const Recipe &recipe)
{
    if (recipe.quasidefinite)
    {
        return std::make_unique<Quasidefinite>();
    }
    if (recipe.silent)
    {
        return std::make_unique<Silent>();
    }
    return std::make_unique<Threshold>();
}

Matrix pair(Real diagonal, Real coupling)
{
    return assemble(2, {{0, 0, diagonal}, {1, 0, coupling}, {1, 1, diagonal}});
}

Matrix crowded()
{
    return assemble(3,
                    {{0, 0, 1.0}, {1, 0, 2.0}, {2, 0, 2.0}, {1, 1, 1.0}, {2, 1, 2.0}, {2, 2, 1.0}});
}

Matrix arrow(Index n)
{
    std::vector<biyos::test::Entry> entries{{0, 0, Real(n)}};
    for (Index i = 1; i < n; ++i)
    {
        entries.push_back({i, 0, 1.0});
        entries.push_back({i, i, 2.0});
    }
    return assemble(n, entries);
}

std::vector<Entry> delaying_at(Index k)
{
    return {{k, k, 0.0},
            {k + 2, k, 1.0},
            {k + 1, k + 1, 1.0},
            {k + 2, k + 1, 1.0},
            {k + 2, k + 2, 1.0}};
}

Matrix delaying()
{
    return assemble(3, delaying_at(0));
}

Matrix near_floor(Real gap)
{
    return assemble(4,
                    {{0, 0, 1e4},
                     {1, 1, 100.0},
                     {3, 1, 1.0},
                     {2, 2, 1e-4 + gap},
                     {3, 2, 1.0},
                     {3, 3, 1e4 + 0.01}});
}

Matrix relayed()
{
    return assemble(5,
                    {{0, 0, 0.0},
                     {1, 0, 0.0},
                     {3, 0, 1.0},
                     {1, 1, 2.0},
                     {2, 1, 1.0},
                     {2, 2, 2.0},
                     {3, 2, 1.0},
                     {4, 2, 1.0},
                     {3, 3, 1.0},
                     {4, 4, 1.0}});
}

Real drawn(Engine &engine, Index row, Index column)
{
    const Real value = dyadic(engine);
    return row == column && column % 2 == 0 ? 0.0 : value;
}

Matrix holed(const Pattern &pattern)
{
    Engine engine(kDrawSeed);
    std::vector<Real> values;
    for (Index j = 0; j < pattern.size(); ++j)
    {
        for (const Index i : pattern.column(j))
        {
            values.push_back(drawn(engine, i, j));
        }
    }
    return {pattern, values};
}

Matrix spread(Index blocks)
{
    std::vector<Entry> entries;
    for (Index b = 0; b < blocks; ++b)
    {
        const std::vector<Entry> block = delaying_at(3 * b);
        entries.insert(entries.end(), block.begin(), block.end());
    }
    return assemble(3 * blocks, entries);
}

std::vector<Entry> block_at(Index start, Index width, Index tail)
{
    const Index stop = start + width;
    std::vector<Entry> entries;
    for (Index j = start; j < stop; ++j)
    {
        entries.push_back({j, j, Real(stop + 2)});
        for (Index i = j + 1; i < stop; ++i)
        {
            entries.push_back({i, j, 1.0});
        }
    }
    for (Index j = stop; j < stop + tail; ++j)
    {
        entries.push_back({j, j, 1.0});
    }
    return entries;
}

std::vector<Entry> leaves_at(Index leaves, Index width, Index tail, Index reach, Index period)
{
    std::vector<Entry> entries = block_at(leaves, width, tail);
    for (Index i = 0; i < leaves; ++i)
    {
        entries.push_back({i, i, Real(i % period)});
        entries.push_back({leaves + i % reach, i, 1.0});
    }
    return entries;
}

Matrix leaves_on(Index leaves, Index width, Index tail, Index reach, Index period)
{
    return assemble(leaves + width + tail, leaves_at(leaves, width, tail, reach, period));
}

Matrix early(Index leaves, Index width, Index tail)
{
    return leaves_on(leaves, width, tail, 1, 1);
}

Matrix paired(Index leaves, Index width, Index tail)
{
    return leaves_on(leaves, width, tail, leaves, 1);
}

Matrix staggered(Index leaves, Index width, Index tail)
{
    return leaves_on(leaves, width, tail, 1, 2);
}

Matrix twigs(Index leaves, Index width, Index stem, Index loose)
{
    const Index stop = leaves * width;
    const Index root = stop + loose;
    std::vector<Entry> entries = block_at(root, stem, 0);
    for (Index j = stop; j < root; ++j)
    {
        entries.insert(entries.end(), {{j, j, 0.0}, {root + j % stem, j, 1.0}});
    }
    for (Index leaf = 0; leaf < stop; leaf += width)
    {
        const std::vector<Entry> block = block_at(leaf, width, 0);
        entries.insert(entries.end(), block.begin(), block.end());
        for (Index j = leaf; j < leaf + width; ++j)
        {
            for (Index i = root; i < root + stem; ++i)
            {
                entries.push_back({i, j, 1.0});
            }
        }
    }
    return assemble(root + stem, entries);
}

Matrix overflowing(Index leaves, Index stem)
{
    const Index root = leaves + 2;
    std::vector<Entry> entries = block_at(root, stem, 0);
    entries.insert(entries.end(),
                   {{0, 0, kLarge}, {1, 0, kLarge}, {1, 1, -kLarge}, {root + stem - 1, 1, 1.0}});
    for (Index i = 2; i < root; ++i)
    {
        entries.push_back({i, i, 1.0});
        entries.push_back({root + i % stem, i, 1.0});
    }
    return assemble(root + stem, entries);
}

Matrix chained(Index links)
{
    const Index root = 2 * links;
    std::vector<Entry> entries = block_at(root, links, 0);
    for (Index k = 0; k < links; ++k)
    {
        const Index zero = 2 * k;
        const Index link = zero + 1;
        const Index next = k + 1 < links ? link + 2 : root;
        entries.insert(entries.end(),
                       {{zero, zero, 0.0},
                        {link, zero, 0.0},
                        {root + k, zero, 1.0},
                        {link, link, 4.0},
                        {next, link, 1.0}});
    }
    return assemble(3 * links, entries);
}

Matrix nested(Index branches, Index stem)
{
    const Index root = 2 * branches;
    std::vector<Entry> entries = block_at(root, stem, 0);
    for (Index leaf = 0; leaf < root; leaf += 2)
    {
        entries.insert(entries.end(),
                       {{leaf, leaf, 0.0},
                        {leaf + 1, leaf, 1.0},
                        {leaf + 1, leaf + 1, 1.0},
                        {root + leaf % stem, leaf + 1, 1.0}});
    }
    return assemble(root + stem, entries);
}

Offset twig_grain()
{
    const Node twig{.start = 0, .stop = kWidth, .front = kWidth + kStem, .parent = 0};
    return flops_of(twig) / kSlices;
}

Matrix star(Index spokes, Index width, Index hub)
{
    const Index root = spokes * width;
    std::vector<Entry> entries = block_at(root, hub, 0);
    for (Index j = 0; j < root; ++j)
    {
        entries.push_back({j, j, Real(j)});
        for (Index i = j + 1; i % width != 0; ++i)
        {
            entries.push_back({i, j, 0.0});
        }
        for (Index i = root; i < root + hub; ++i)
        {
            entries.push_back({i, j, 1.0});
        }
    }
    return assemble(root + hub, entries);
}

SignList signs_of(const Block &dense)
{
    return biyos::test::signs_of(dense, dense.rows());
}

std::vector<System> regular_systems()
{
    std::vector<System> regular;
    for (const System &system : mixed_systems())
    {
        if (system.inertia.zero == 0)
        {
            regular.push_back(system);
        }
    }
    return regular;
}

void expect_event(const Event &event,
                  std::string_view text,
                  const std::vector<std::string> &names,
                  const std::vector<std::string> &values)
{
    EXPECT_EQ(event.level, EventLevel::Info);
    EXPECT_EQ(event.module, "linalg");
    EXPECT_EQ(event.text, text);
    ASSERT_EQ(event.fields.size(), names.size());
    for (std::size_t k = 0; k < names.size(); ++k)
    {
        EXPECT_EQ(event.fields[k].name, names[k]);
        EXPECT_EQ(event.fields[k].value, values[k]);
    }
}

void expect_regrown(const Event &event, const std::vector<std::string> &values)
{
    expect_event(event, kRegrown, {"values", "rows", "stack", "held", "front"}, values);
}

void expect_widened(const Event &event, const std::vector<std::string> &values)
{
    expect_event(event, kWidened, {"front", "held", "columns"}, values);
}

template <typename R, typename Made> struct Counted
{
    int *made;

    std::unique_ptr<R> operator()(const Lookup &) const
    {
        ++*made;
        return std::make_unique<Made>();
    }
};

std::unique_ptr<LinearSolver> selected(Env &env)
{
    return env.registry().make<LinearSolver>("multifrontal", Lookup(env.options()));
}

class MultifrontalTest : public testing::Test
{
  protected:
    std::unique_ptr<Multifrontal> made(const Recipe &recipe,
                                       std::unique_ptr<Kernel> kernel = std::make_unique<Native>())
    {
        Pivoting::Settings settings = kSettings;
        settings.u = recipe.u;
        settings.small = recipe.small;
        return std::make_unique<Multifrontal>(
            Multifrontal::Bricks{.scaling = scaling_of(recipe, pool_),
                                 .ordering = ordering_of(recipe),
                                 .pivoting = pivoting_of(recipe),
                                 .kernel = std::move(kernel)},
            settings,
            Settings{.costs = recipe.costs, .slack = recipe.slack},
            Threads{.pool = pool_, .count = recipe.threads, .grain = recipe.grain},
            kSeed);
    }

    const Report &factored(LinearSolver &solver, const Matrix &a, const Hints &hints = {})
    {
        solver.analyse(a.pattern(), hints, timing_);
        return solver.factor(a.values(), timing_);
    }

    const Report &limited(LinearSolver &solver, const Matrix &a)
    {
        const Deadline deadline(Lookup(env_.options()), env_.clock(), env_.interrupt());
        solver.analyse(a.pattern(), {}, timing_);
        return solver.factor(a.values(), timing_, &deadline);
    }

    void expect_refused(LinearSolver &solver, Index size)
    {
        Block b(size, 1);
        EXPECT_EQ(refusal([&] { solved(solver, Part::All, b); }),
                  "invalid argument: solve: factor claims nothing");
    }

    void expect_rebuilt(const Multifrontal &solver, const Block &dense) const
    {
        biyos::test::expect_rebuilt(tolerances_,
                                    restored(solver.factors()),
                                    scaled(dense, solver.scale()));
    }

    void expect_system(const Recipe &recipe, const System &system, const Hints &hints = {})
    {
        const auto solver = made(recipe);
        const Report &report = factored(*solver, system.matrix, hints);
        ASSERT_NE(report.claim, Report::Claim::None);
        EXPECT_EQ(report.inertia, system.inertia);
        EXPECT_EQ(report.rank, system.inertia.rank());
        EXPECT_EQ(report.zeros.size(), to_size(report.inertia.zero));
        expect_rebuilt(*solver, system.dense);
    }

    Block solved(LinearSolver &solver, Part part, Block b)
    {
        solver.solve(part, b, timing_);
        return b;
    }

    void expect_solved(LinearSolver &solver, const Matrix &a, const Hints &hints = {})
    {
        ASSERT_NE(factored(solver, a, hints).claim, Report::Claim::None);
        const Block b = sides(a.pattern().size(), kSides);
        expect_close(tolerances_, applied(a, solved(solver, Part::All, b)), b);
    }

    void expect_solved(const Recipe &recipe, const Matrix &a, const Hints &hints = {})
    {
        expect_solved(*made(recipe), a, hints);
    }

    void expect_parts(LinearSolver &solver, const Matrix &a)
    {
        const Block b = sides(a.pattern().size(), kSides);
        const Block whole = solved(solver, Part::All, b);
        const Block lower = solved(solver, Part::Lower, b);
        const Block middle = solved(solver, Part::Diagonal, lower);
        EXPECT_EQ(bits_of(solved(solver, Part::Upper, middle)), bits_of(whole));
        EXPECT_EQ(bits_of(solved(solver, Part::DiagonalUpper, lower)), bits_of(whole));
    }

    void expect_same(const Recipe &recipe, const Recipe &other, const Matrix &a, const Hints &hints)
    {
        const auto solver = made(recipe);
        const auto twin = made(other);
        const Report &report = factored(*solver, a, hints);
        const Report &copy = factored(*twin, a, hints);
        ASSERT_NE(report.claim, Report::Claim::None);
        EXPECT_EQ(copy.claim, report.claim);
        EXPECT_EQ(copy.inertia, report.inertia);
        EXPECT_EQ(copy.delayed, report.delayed);
        EXPECT_EQ(copy.zeros, report.zeros);
        EXPECT_EQ(stored_indices(twin->factors()), stored_indices(solver->factors()));
        EXPECT_EQ(stored_bits(twin->factors()), stored_bits(solver->factors()));
        if (report.inertia.zero > 0)
        {
            return;
        }
        const Block b = sides(a.pattern().size(), kSides);
        EXPECT_EQ(bits_of(solved(*twin, Part::All, b)), bits_of(solved(*solver, Part::All, b)));
    }

    void expect_shelved(const Recipe &recipe, const Matrix &a, const Hints &hints = {})
    {
        Recipe shelved = recipe;
        shelved.grain = 1;
        expect_same(recipe, shelved, a, hints);
    }

    void expect_threaded(const Recipe &recipe, const Matrix &a)
    {
        for (const std::size_t threads : kThreads)
        {
            Recipe threaded = recipe;
            threaded.threads = threads;
            expect_same(recipe, threaded, a, {});
        }
    }

    std::ptrdiff_t regrowths(const Recipe &recipe, const Matrix &a)
    {
        events_.clear();
        expect_solved(recipe, a);
        return std::ranges::count(events_, kRegrown, &Event::text);
    }

    int record()
    {
        const auto add = [this](const Event &event) { events_.push_back(event); };
        return env_.events().add_hook(EventKind::Message, EventLevel::Debug, add);
    }

    Env env_;
    Pool pool_{kPool};
    Tolerances tolerances_{Lookup(env_.options())};
    TimingTree tree_;
    Timing timing_{env_.stream(), tree_};
    std::vector<Event> events_;
};

}

TEST_F(MultifrontalTest, Capabilities)
{
    const LinearSolver::Capabilities claimed = made({})->capabilities();
    EXPECT_TRUE(claimed.inertia);
    EXPECT_TRUE(claimed.certified);
    EXPECT_TRUE(claimed.reentrant);
    EXPECT_TRUE(claimed.repeatable);
    EXPECT_TRUE(claimed.invariant);
    EXPECT_FALSE(claimed.quasidefinite);
    EXPECT_TRUE(claimed.threads);
    EXPECT_FALSE(claimed.inexact);
    EXPECT_FALSE(claimed.parallel_solve);
    EXPECT_FALSE(claimed.sparse_side);
    EXPECT_FALSE(claimed.schur);
    EXPECT_FALSE(claimed.bordering);
    EXPECT_FALSE(claimed.rank_update);
    EXPECT_FALSE(claimed.partial_refactor);
    EXPECT_FALSE(claimed.null_basis);
    EXPECT_FALSE(claimed.mixed_precision);
    EXPECT_FALSE(claimed.gpu);
    EXPECT_FALSE(claimed.out_of_core);
    EXPECT_FALSE(claimed.low_rank);
    EXPECT_TRUE(claimed.partial);
    EXPECT_TRUE(made({.quasidefinite = true})->capabilities().quasidefinite);
}

TEST_F(MultifrontalTest, Uncertified)
{
    EXPECT_FALSE(made({.quasidefinite = true})->capabilities().certified);
    EXPECT_FALSE(made({.silent = true})->capabilities().certified);
    EXPECT_FALSE(made({}, std::make_unique<Spy>(false))->capabilities().certified);
    auto blas = std::make_unique<Blas>(std::make_unique<Spy>(false));
    EXPECT_FALSE(made({}, std::move(blas))->capabilities().certified);
}

TEST_F(MultifrontalTest, Rebuilt)
{
    for (const System &system : mixed_systems())
    {
        for (const Costs &costs : kCosts)
        {
            expect_system({.costs = costs, .small = kRoundoff}, system);
            expect_system({.amd = false, .costs = costs, .small = kRoundoff}, system);
        }
    }
}

TEST_F(MultifrontalTest, Scaled)
{
    std::uint64_t seed = 0;
    for (const System &system : mixed_systems())
    {
        const System spread = badly_scaled(system, ++seed, kMild);
        expect_system({.ruiz = true, .costs = kUnmerged, .small = kRoundoff}, spread);
        expect_system({.ruiz = true, .small = kRoundoff}, spread);
    }
}

TEST_F(MultifrontalTest, Rescaled)
{
    const auto solver = made({.ruiz = true, .costs = kUnmerged});
    Ruiz ruiz(kSweeps, kRuizTol, Norms(pool_, 1));
    std::uint64_t seed = 0;
    for (const System &system : mixed_systems())
    {
        const System spread = badly_scaled(system, ++seed, kMild);
        solver->analyse(system.matrix.pattern(), {}, timing_);
        for (const Matrix *a : {&spread.matrix, &system.matrix})
        {
            solver->factor(a->values(), timing_);
            EXPECT_TRUE(std::ranges::equal(solver->scale(), scaled(ruiz, *a).d, identical));
        }
    }
}

TEST_F(MultifrontalTest, Quasidefinite)
{
    for (const System &system : biyos::test::quasidefinite_systems())
    {
        const SignList signs = signs_of(system.dense);
        for (const Costs &costs : kCosts)
        {
            expect_system({.quasidefinite = true, .costs = costs}, system, {.signs = signs});
        }
    }
}

TEST_F(MultifrontalTest, Columns)
{
    const auto solver = made({});
    for (const System &system : regular_systems())
    {
        ASSERT_NE(factored(*solver, system.matrix).claim, Report::Claim::None);
        const Block b = sides(system.matrix.pattern().size(), kSides);
        for (const Part part :
             {Part::All, Part::Lower, Part::Diagonal, Part::Upper, Part::DiagonalUpper})
        {
            const Block whole = solved(*solver, part, b);
            for (Index j = 0; j < kSides; ++j)
            {
                EXPECT_EQ(bits_of(solved(*solver, part, column_of(b, j))),
                          bits_of(column_of(whole, j)));
            }
        }
    }
}

TEST_F(MultifrontalTest, Delayed)
{
    record();
    const Matrix a = delaying();
    const auto solver = made({.amd = false, .costs = kUnmerged, .slack = 0.25});
    const Report &report = factored(*solver, a);
    EXPECT_EQ(report.claim, Report::Claim::Exact);
    EXPECT_EQ(report.inertia, (Inertia{.positive = 2, .negative = 1, .zero = 0}));
    EXPECT_EQ(report.delayed, 1);
    EXPECT_EQ(report.statistics.front, 2);
    EXPECT_EQ(report.statistics.supernodes, 3);
    EXPECT_EQ(report.statistics.entries, Offset{5});
    EXPECT_EQ(report.statistics.stored, Offset{5});
    EXPECT_EQ(report.statistics.flops, Offset{6});
    EXPECT_EQ(report.statistics.stack, Offset{6});
    EXPECT_EQ(report.statistics.depth, 2);
    expect_rebuilt(*solver, biyos::test::dense_of(a));
    ASSERT_EQ(events_.size(), 1U);
    expect_regrown(events_[0], {"7", "7", "6", "0", "3"});
    EXPECT_EQ(solver->factor(a.values(), timing_).delayed, 1);
    EXPECT_EQ(events_.size(), 1U);
}

TEST_F(MultifrontalTest, Relayed)
{
    const auto solver = made({.amd = false, .costs = kUnmerged});
    const Report &report = factored(*solver, relayed());
    EXPECT_EQ(report.claim, Report::Claim::Exact);
    EXPECT_EQ(report.statistics.supernodes, 3);
    EXPECT_EQ(report.delayed, 1);
}

TEST_F(MultifrontalTest, Holed)
{
    const Matrix a = holed(scattered(kGraphSeed, kScattered, 2 * kScattered));
    const auto solver = made({.costs = kUnmerged});
    const auto twin = made({.costs = kUnmerged, .grain = 1, .threads = kPool});
    const Report &report = factored(*solver, a);
    const Report &copy = factored(*twin, a);
    ASSERT_NE(report.claim, Report::Claim::None);
    EXPECT_EQ(report.delayed, kHoled);
    EXPECT_EQ(copy.delayed, report.delayed);
}

TEST_F(MultifrontalTest, Regrown)
{
    record();
    const Matrix a = delaying();
    const auto solver = made({.amd = false, .costs = kUnmerged, .slack = 0.0});
    EXPECT_EQ(factored(*solver, a).claim, Report::Claim::Exact);
    expect_rebuilt(*solver, biyos::test::dense_of(a));
    ASSERT_EQ(events_.size(), 2U);
    expect_regrown(events_[0], {"5", "5", "4", "0", "2"});
    expect_regrown(events_[1], {"9", "9", "8", "0", "2"});
}

TEST_F(MultifrontalTest, Held)
{
    record();
    const Matrix a = early(kDelays, kWidth, kDelays);
    const auto solver = made({.amd = false, .costs = kUnmerged, .slack = 0.0, .grain = 1});
    EXPECT_EQ(factored(*solver, a).claim, Report::Claim::Exact);
    expect_rebuilt(*solver, biyos::test::dense_of(a));
    ASSERT_EQ(events_.size(), 6U);
    expect_regrown(events_[1], {"48", "18", "36", "0", "6"});
    expect_regrown(events_[2], {"48", "18", "44", "0", "6"});
}

TEST_F(MultifrontalTest, Reserved)
{
    record();
    const std::vector<std::vector<std::string>> reserves{{"169", "576"}, {"338", "576"}};
    for (std::size_t lanes = 1; lanes <= reserves.size(); ++lanes)
    {
        events_.clear();
        const Recipe recipe{.amd = false,
                            .costs = kUnmerged,
                            .slack = 0.0,
                            .grain = kFine,
                            .threads = lanes};
        EXPECT_EQ(factored(*made(recipe), star(kSpokes, kSpoke, kHub)).claim, Report::Claim::Exact);
        ASSERT_FALSE(events_.empty());
        EXPECT_EQ(events_[0].fields[kStackField].value, reserves[lanes - 1][0]) << lanes;
        EXPECT_EQ(events_[0].fields[kHeldField].value, reserves[lanes - 1][1]) << lanes;
    }
}

TEST_F(MultifrontalTest, Geometric)
{
    record();
    const Recipe tight{.amd = false, .costs = kUnmerged, .slack = 0.0};
    const Recipe roomy{.amd = false, .costs = kUnmerged, .slack = kRoomy};
    const Matrix a = chained(kLong);
    EXPECT_EQ(regrowths(tight, a), regrowths(tight, chained(kShort)));
    EXPECT_EQ(regrowths(roomy, a), 0);
    expect_same(tight, roomy, a, {});
}

TEST_F(MultifrontalTest, Widened)
{
    record();
    const Matrix a = delaying();
    const auto solver = made({.amd = false, .costs = kUnmerged, .slack = 0.0});
    expect_solved(*solver, a);
    ASSERT_EQ(events_.size(), 3U);
    expect_widened(events_[2], {"2", "0", std::to_string(LinearSolver::kPanel)});
    EXPECT_EQ(solver->factor(a.values(), timing_).claim, Report::Claim::Exact);
    EXPECT_EQ(events_.size(), 3U);
}

TEST_F(MultifrontalTest, Taller)
{
    record();
    const auto solver = made({.amd = false, .costs = kUnmerged, .slack = 0.0});
    const Report &report = factored(*solver, chained(kShort));
    EXPECT_GT(report.delayed, 0);
    ASSERT_FALSE(events_.empty());
    expect_widened(events_.back(), {std::to_string(report.statistics.front), "0", "1"});
}

TEST_F(MultifrontalTest, Wider)
{
    record();
    const Matrix a = star(kSpokes, kSpoke, kHub);
    const Index size = a.pattern().size();
    const Block b = sides(size, kSides);
    const auto solver = made({});
    const auto twin = made({});
    EXPECT_EQ(factored(*solver, a).claim, Report::Claim::Exact);
    EXPECT_EQ(factored(*twin, a).claim, Report::Claim::Exact);
    solved(*solver, Part::All, Block(size, 1));
    EXPECT_TRUE(events_.empty());
    const Block x = solved(*solver, Part::All, b);
    EXPECT_EQ(events_.size(), 1U);
    EXPECT_EQ(bits_of(solved(*solver, Part::All, b)), bits_of(x));
    EXPECT_EQ(events_.size(), 1U);
    EXPECT_EQ(bits_of(solved(*twin, Part::All, b)), bits_of(x));
}

TEST_F(MultifrontalTest, Parted)
{
    record();
    const Matrix a = twigs(kBranches, kBlock, kTrunk, 0);
    const auto solver = made({.costs = kUnmerged});
    expect_solved(*solver, a);
    expect_parts(*solver, a);
    ASSERT_EQ(events_.size(), 1U);
    expect_widened(events_[0], {"140", "1600", std::to_string(LinearSolver::kPanel)});
}

TEST_F(MultifrontalTest, Roomy)
{
    record();
    const Matrix a = twigs(kBranches, kBlock, kStout, 1);
    EXPECT_EQ(factored(*made({.costs = kUnmerged, .slack = 0.0}), a).delayed, 1);
    EXPECT_EQ(std::ranges::count(events_, kWidened, &Event::text), 1);
    events_.clear();
    EXPECT_EQ(factored(*made({.costs = kUnmerged, .slack = kRoomy}), a).delayed, 1);
    EXPECT_EQ(std::ranges::count(events_, kWidened, &Event::text), 0);
}

TEST_F(MultifrontalTest, Wide)
{
    record();
    const Matrix a = early(1, kWidth, kTail);
    const Block wide(a.pattern().size(), 2);
    std::vector<Real> calm(a.values().begin(), a.values().end());
    std::ranges::replace(calm, 0.0, 1.0);
    const auto solver = made({.amd = false, .costs = kUnmerged, .slack = 0.0});
    EXPECT_EQ(factored(*solver, {a.pattern(), calm}).delayed, 0);
    solved(*solver, Part::All, wide);
    events_.clear();
    EXPECT_EQ(solver->factor(a.values(), timing_).delayed, 1);
    EXPECT_EQ(std::ranges::count(events_, kWidened, &Event::text), 1);
    events_.clear();
    solved(*solver, Part::All, wide);
    EXPECT_TRUE(events_.empty());
}

TEST_F(MultifrontalTest, Early)
{
    record();
    const auto solver = made({.amd = false, .costs = kUnmerged, .slack = 0.2});
    constexpr Index kLeaves = 4;
    const Report &report = factored(*solver, early(kLeaves, kWidth, kTail));
    EXPECT_EQ(report.claim, Report::Claim::Exact);
    EXPECT_EQ(report.delayed, kLeaves);
    ASSERT_EQ(events_.size(), 3U);
    ASSERT_EQ(events_[0].fields.size(), 5U);
    EXPECT_EQ(events_[0].fields[kStackField].value, std::to_string(report.statistics.stack));
}

TEST_F(MultifrontalTest, Excess)
{
    record();
    const auto solver = made({.amd = false, .costs = kUnmerged, .slack = 0.0});
    EXPECT_EQ(factored(*solver, early(1, kWidth, kTail)).claim, Report::Claim::Exact);
    ASSERT_EQ(events_.size(), 4U);
    expect_regrown(events_[0], {"98", "68", "72", "0", "12"});
    expect_regrown(events_[1], {"196", "68", "72", "0", "12"});
    expect_regrown(events_[2], {"196", "136", "72", "0", "12"});
}

TEST_F(MultifrontalTest, Spread)
{
    record();
    constexpr Index kBlocks = 6;
    const Matrix a = spread(kBlocks);
    const auto solver = made({.amd = false, .costs = kUnmerged, .slack = 2.0});
    const Report &report = factored(*solver, a);
    EXPECT_EQ(report.claim, Report::Claim::Exact);
    EXPECT_EQ(report.delayed, kBlocks);
    EXPECT_TRUE(events_.empty());
}

TEST_F(MultifrontalTest, Padded)
{
    record();
    const auto solver = made({.amd = false, .costs = kUnmerged, .slack = 2.0});
    const Report &report = factored(*solver, early(1, kWidth, kTail));
    EXPECT_EQ(report.delayed, 1);
    EXPECT_EQ(report.statistics.front, kWidth + 1);
    EXPECT_TRUE(events_.empty());
}

TEST_F(MultifrontalTest, Statistics)
{
    const auto solver = made({.amd = false, .costs = kUnmerged});
    const Matrix a = arrow(4);
    EXPECT_EQ(solver->analyse(a.pattern(), {}, timing_).statistics.entries, Offset{10});
    const auto statistics = solver->factor(a.values(), timing_).statistics;
    EXPECT_EQ(statistics.entries, Offset{10});
    EXPECT_EQ(statistics.front, 4);
    EXPECT_EQ(statistics.supernodes, 1);
    EXPECT_EQ(statistics.stored, Offset{10});
    EXPECT_EQ(statistics.stack, Offset{16});
    EXPECT_EQ(statistics.depth, 1);
}

TEST_F(MultifrontalTest, Hints)
{
    const Matrix a = arrow(6);
    const auto solver = made({.costs = kUnmerged});
    EXPECT_EQ(factored(*solver, a).statistics.front, 2);
    const std::vector<Index> natural{0, 1, 2, 3, 4, 5};
    EXPECT_EQ(factored(*solver, a, {.order = natural}).statistics.front, 6);
    const std::vector<Real> scale{0.5, 2.0, 1.0, 4.0, 0.25, 1.0};
    const Report &report = factored(*solver, a, {.scale = scale});
    EXPECT_EQ(report.claim, Report::Claim::Exact);
    EXPECT_TRUE(std::ranges::equal(solver->scale(), scale));
    expect_rebuilt(*solver, biyos::test::dense_of(a));
}

TEST_F(MultifrontalTest, Zeros)
{
    const auto solver = made({.amd = false});
    const Report &report = factored(*solver, pair(1.0, 1.0));
    EXPECT_EQ(report.claim, Report::Claim::Exact);
    EXPECT_EQ(report.inertia, (Inertia{.positive = 1, .negative = 0, .zero = 1}));
    EXPECT_EQ(report.rank, 1);
    EXPECT_EQ(report.zeros, (std::vector<Index>{1}));
    const std::vector<Index> reversed{1, 0};
    EXPECT_EQ(factored(*solver, pair(1.0, 1.0), {.order = reversed}).zeros,
              (std::vector<Index>{0}));
    const Matrix pairs =
        assemble(4, {{0, 0, 1.0}, {1, 0, 1.0}, {1, 1, 1.0}, {2, 2, 1.0}, {3, 2, 1.0}, {3, 3, 1.0}});
    const std::vector<Index> backward{3, 2, 1, 0};
    EXPECT_EQ(factored(*solver, pairs, {.order = backward}).zeros, (std::vector<Index>{0, 2}));
}

TEST_F(MultifrontalTest, Perturbed)
{
    const auto solver = made({.quasidefinite = true, .amd = false, .costs = kUnmerged});
    const Matrix a = assemble(2, {{0, 0, -1.0}, {1, 1, 1.0}});
    const SignList signs{1, 1};
    const Report &report = factored(*solver, a, {.signs = signs});
    EXPECT_EQ(report.claim, Report::Claim::Perturbed);
    EXPECT_EQ(report.perturbed, 1);
    EXPECT_EQ(report.inertia, (Inertia{.positive = 2, .negative = 0, .zero = 0}));
}

TEST_F(MultifrontalTest, Overflow)
{
    const auto solver = made({});
    const Matrix a = assemble(2, {{0, 0, kLarge}, {1, 0, kLarge}, {1, 1, -kLarge}});
    const Report &report = factored(*solver, a);
    EXPECT_EQ(report.claim, Report::Claim::None);
    EXPECT_EQ(report.inertia, (Inertia{.positive = 0, .negative = 0, .zero = 0}));
    EXPECT_TRUE(report.zeros.empty());
    EXPECT_EQ(report.rank, 0);
    EXPECT_EQ(report.statistics.entries, Offset{3});
    EXPECT_EQ(report.statistics.supernodes, 1);
    const Report &again = factored(*solver, pair(2.0, 1.0));
    EXPECT_EQ(again.claim, Report::Claim::Exact);
    EXPECT_EQ(again.rank, 2);
}

TEST_F(MultifrontalTest, Nonfinite)
{
    record();
    const Matrix a = assemble(4,
                              {{0, 0, kLarge},
                               {1, 0, kLarge},
                               {3, 0, 1.0},
                               {1, 1, -kLarge},
                               {3, 1, 1.0},
                               {2, 2, 1.0},
                               {3, 2, 1.0},
                               {3, 3, 1.0}});
    const auto solver = made({.amd = false, .costs = kUnmerged, .slack = 0.0});
    const Report &report = factored(*solver, a);
    EXPECT_EQ(report.claim, Report::Claim::None);
    EXPECT_EQ(report.statistics.supernodes, 3);
    EXPECT_TRUE(events_.empty());
}

TEST_F(MultifrontalTest, Leftover)
{
    const auto strict = made({.u = kStrict});
    EXPECT_EQ(factored(*strict, crowded()).claim, Report::Claim::None);
    const auto solver = made({});
    const Report &report = factored(*solver, crowded());
    EXPECT_EQ(report.claim, Report::Claim::Exact);
    EXPECT_EQ(report.inertia, (Inertia{.positive = 1, .negative = 2, .zero = 0}));
}

TEST_F(MultifrontalTest, Improve)
{
    const auto solver = made({.u = kLoose});
    EXPECT_EQ(factored(*solver, crowded()).claim, Report::Claim::Exact);
    EXPECT_TRUE(solver->improve());
    EXPECT_EQ(solver->factor(crowded().values(), timing_).claim, Report::Claim::Exact);
    EXPECT_TRUE(solver->improve());
    EXPECT_EQ(solver->factor(crowded().values(), timing_).claim, Report::Claim::None);
    EXPECT_FALSE(solver->improve());
    EXPECT_FALSE(made({.quasidefinite = true})->improve());
    EXPECT_FALSE(made({.u = 0.0})->improve());
}

TEST_F(MultifrontalTest, Empty)
{
    const auto solver = made({});
    const Report &report = factored(*solver, assemble(0, {}));
    EXPECT_EQ(report.claim, Report::Claim::Exact);
    EXPECT_EQ(report.rank, 0);
    EXPECT_EQ(report.statistics.supernodes, 0);
}

TEST_F(MultifrontalTest, Solved)
{
    for (const System &system : regular_systems())
    {
        for (const Costs &costs : kCosts)
        {
            expect_solved({.costs = costs}, system.matrix);
            expect_solved({.amd = false, .costs = costs}, system.matrix);
        }
    }
}

TEST_F(MultifrontalTest, Scales)
{
    std::uint64_t seed = 0;
    for (const System &system : regular_systems())
    {
        const System spread = badly_scaled(system, ++seed, kMild);
        expect_solved({.ruiz = true, .costs = kUnmerged}, spread.matrix);
        const std::vector<Real> scale(to_size(spread.matrix.pattern().size()), 0.5);
        expect_solved({.costs = kUnmerged}, spread.matrix, {.scale = scale});
    }
}

TEST_F(MultifrontalTest, Floored)
{
    const Matrix a = assemble(2, {{0, 0, 1.0}, {1, 0, 1.0}, {1, 1, 1.0 + 1e-9}});
    const auto loose = made({.small = 1e-8});
    EXPECT_EQ(factored(*loose, a).zeros, (std::vector<Index>{1}));
    const auto tight = made({.small = 1e-10});
    EXPECT_TRUE(factored(*tight, a).zeros.empty());
    const std::vector<Real> scale{1e-3, 1.0};
    EXPECT_EQ(factored(*loose, a, {.scale = scale}).zeros, (std::vector<Index>{0}));
}

TEST_F(MultifrontalTest, Small)
{
    const Matrix a = assemble(2, {{0, 0, 1e6}, {1, 1, 1e-3}});
    const auto solver = made({.small = 1e-8});
    const Report &report = factored(*solver, a);
    EXPECT_TRUE(report.zeros.empty());
    EXPECT_EQ(report.inertia.positive, 2);
}

TEST_F(MultifrontalTest, Large)
{
    const Matrix a = assemble(2, {{0, 0, 1e6}, {1, 1, 1.0}});
    const auto solver = made({.ruiz = true, .small = 1e-4});
    const Report &report = factored(*solver, a);
    EXPECT_EQ(report.inertia, (Inertia{.positive = 2, .negative = 0, .zero = 0}));
}

TEST_F(MultifrontalTest, Tiny)
{
    const Matrix a = assemble(2, {{0, 0, 1e-6}, {1, 1, 1.0}});
    const auto solver = made({.small = 1e-4});
    const Report &report = factored(*solver, a);
    EXPECT_EQ(report.inertia, (Inertia{.positive = 2, .negative = 0, .zero = 0}));
}

TEST_F(MultifrontalTest, Dependent)
{
    const System system = dependent();
    for (const bool amd : {false, true})
    {
        const auto solver =
            made({.ruiz = true, .amd = amd, .costs = kUnmerged, .small = kPivotZero});
        const Report &report = factored(*solver, system.matrix);
        EXPECT_EQ(report.inertia, system.inertia);
        EXPECT_EQ(report.rank, 4);
        EXPECT_EQ(report.zeros.size(), 1U);
    }
}

TEST_F(MultifrontalTest, DelayedFloor)
{
    const auto solver = made({.amd = false, .costs = kUnmerged, .slack = 0.25, .small = 1e-8});
    const Report above = factored(*solver, near_floor(2e-8));
    EXPECT_EQ(above.delayed, 1);
    EXPECT_EQ(above.inertia, (Inertia{.positive = 4, .negative = 0, .zero = 0}));
    const Report below = factored(*solver, near_floor(5e-9));
    EXPECT_EQ(below.delayed, 1);
    EXPECT_EQ(below.inertia, (Inertia{.positive = 3, .negative = 0, .zero = 1}));
    EXPECT_EQ(below.zeros, (std::vector<Index>{2}));
}

TEST_F(MultifrontalTest, Postponed)
{
    expect_solved({.amd = false, .costs = kUnmerged, .slack = 0.25}, delaying());
    expect_solved({.amd = false, .costs = kUnmerged, .slack = 0.0}, delaying());
    expect_solved({.amd = false, .costs = kUnmerged, .slack = 0.2}, paired(4, kWidth, kTail));
    expect_solved({.amd = false, .costs = kUnmerged, .slack = 0.0}, early(1, kWidth, kTail));
    expect_solved({.amd = false, .costs = kUnmerged, .slack = 2.0}, spread(6));
    expect_solved({.u = kLoose}, crowded());
}

TEST_F(MultifrontalTest, Composed)
{
    const auto solver = made({.amd = false, .costs = kUnmerged, .slack = 0.2});
    const Matrix a = paired(4, kWidth, kTail);
    EXPECT_EQ(factored(*solver, a).delayed, 4);
    expect_parts(*solver, a);
    for (const System &system : regular_systems())
    {
        factored(*solver, system.matrix);
        expect_parts(*solver, system.matrix);
    }
}

TEST_F(MultifrontalTest, Shelved)
{
    const Matrix systems[] = {early(kBranches, kBlock, kTail),
                              paired(kBranches, kBlock, kTail),
                              staggered(kBranches, kBlock, kTail)};
    for (const Matrix &a : systems)
    {
        for (const Costs &costs : kCosts)
        {
            expect_shelved({.amd = false, .costs = costs, .slack = 0.0}, a);
            expect_shelved({.ruiz = true, .costs = costs}, a);
        }
    }
}

TEST_F(MultifrontalTest, Threaded)
{
    const Matrix systems[] = {early(kBranches, kBlock, kTail),
                              paired(kBranches, kBlock, kTail),
                              staggered(kBranches, kBlock, kTail),
                              staggered(kBranches, kBroad, kTail)};
    for (const Matrix &a : systems)
    {
        expect_threaded({.amd = false, .costs = kUnmerged, .slack = 0.0, .grain = 1}, a);
        expect_threaded({.ruiz = true, .grain = 1}, a);
        expect_threaded({}, a);
    }
}

TEST_F(MultifrontalTest, Faulted)
{
    const Matrix a = staggered(kBranches, kBlock, kTail);
    const auto clean = made({.grain = 1});
    ASSERT_NE(factored(*clean, a).claim, Report::Claim::None);
    for (const std::size_t threads : kThreads)
    {
        const auto solver = made({.grain = 1, .threads = threads}, std::make_unique<Spy>(true));
        failure([&] { factored(*solver, a); }, ErrorKind::Internal);
        ASSERT_NE(factored(*solver, a).claim, Report::Claim::None);
        EXPECT_EQ(stored_bits(solver->factors()), stored_bits(clean->factors()));
    }
}

TEST_F(MultifrontalTest, Interrupted)
{
    const Matrix a = staggered(kBranches, kBlock, kTail);
    auto owned = std::make_unique<Spy>(false);
    const Spy &spy = *owned;
    const auto solver = made({.grain = 1, .threads = kPool}, std::move(owned));
    solver->analyse(a.pattern(), {}, timing_);
    const Deadline deadline(Lookup(env_.options()), env_.clock(), env_.interrupt());
    env_.interrupt().request();
    EXPECT_EQ(solver->factor(a.values(), timing_, &deadline).claim, Report::Claim::None);
    EXPECT_EQ(spy.products(), 0);
    expect_refused(*solver, a.pattern().size());
}

TEST_F(MultifrontalTest, Halted)
{
    const Matrix a = twigs(kBranches, kWidth, kStem, 0);
    auto counted = std::make_unique<Spy>(false);
    const Spy &whole = *counted;
    const auto clean = made({.grain = twig_grain()}, std::move(counted));
    ASSERT_NE(factored(*clean, a).claim, Report::Claim::None);
    for (const std::size_t threads : {std::size_t{1}, kPool})
    {
        auto owned = std::make_unique<Spy>(env_.interrupt());
        const Spy &spy = *owned;
        const auto solver = made({.grain = twig_grain(), .threads = threads}, std::move(owned));
        EXPECT_EQ(limited(*solver, a).claim, Report::Claim::None);
        EXPECT_GT(spy.products(), 0);
        EXPECT_LT(spy.products(), whole.products());
        expect_refused(*solver, a.pattern().size());
        ASSERT_NE(limited(*solver, a).claim, Report::Claim::None);
        EXPECT_EQ(stored_bits(solver->factors()), stored_bits(clean->factors()));
    }
}

TEST_F(MultifrontalTest, NoRegrowth)
{
    record();
    const Recipe tight{.amd = false, .costs = kUnmerged, .slack = 0.0, .grain = twig_grain()};
    const Matrix a = twigs(kBranches, kWidth, kStem, kStem);
    EXPECT_GT(regrowths(tight, a), 0);
    events_.clear();
    const auto solver = made(tight, std::make_unique<Spy>(env_.interrupt()));
    EXPECT_EQ(limited(*solver, a).claim, Report::Claim::None);
    EXPECT_EQ(std::ranges::count(events_, kRegrown, &Event::text), 0);
}

TEST_F(MultifrontalTest, Striped)
{
    const Matrix a = staggered(kBranches, kBroad, kTail);
    auto owned = std::make_unique<Spy>(false);
    const Spy &spy = *owned;
    const auto solver = made({.grain = kWhole, .threads = kPool}, std::move(owned));
    const Report &report = factored(*solver, a);
    ASSERT_NE(report.claim, Report::Claim::None);
    EXPECT_GT(report.statistics.front, kWide);
    EXPECT_LT(spy.widest(), kWide);
}

TEST_F(MultifrontalTest, Registered)
{
    const auto env = linalg_env();
    const std::vector<Option> options{Option::PivotThresholdU, Option::Seed};
    EXPECT_TRUE(std::ranges::equal(env->registry().options<LinearSolver>("multifrontal"), options));
    const std::string_view doc = biyos::row_of(biyos::option_table(), Option::LinalgFactor).doc;
    EXPECT_NE(doc.find("multifrontal"), std::string_view::npos);
    const auto loose = selected(*env);
    EXPECT_EQ(factored(*loose, crowded()).claim, Report::Claim::Exact);
    env->options().set_double(Option::PivotThresholdU, kStrict);
    const auto strict = selected(*env);
    EXPECT_EQ(factored(*strict, crowded()).claim, Report::Claim::None);
}

TEST_F(MultifrontalTest, Default)
{
    const auto env = linalg_env();
    const auto solver = env->registry().select<LinearSolver>(Lookup(env->options()));
    EXPECT_NE(dynamic_cast<Multifrontal *>(solver.get()), nullptr);
}

TEST_F(MultifrontalTest, Selected)
{
    const auto env = linalg_env();
    int built = 0;
    env->registry().add_user<Scaling>("counted", Counted<Scaling, Unscaled>{&built});
    env->registry().add_user<Ordering>("counted", Counted<Ordering, Natural>{&built});
    env->registry().add_user<Kernel>("counted", Counted<Kernel, Native>{&built});
    env->options().set_string(Option::LinalgScale, "counted");
    env->options().set_string(Option::LinalgOrder, "counted");
    env->options().set_string(Option::LinalgKernel, "counted");
    const auto solver = selected(*env);
    EXPECT_EQ(built, 3);
    expect_solved(*solver, pair(2.0, 1.0));
}

TEST_F(MultifrontalTest, Timed)
{
    factored(*made({}), pair(2.0, 1.0));
    const auto named = [](const TimingTree::Node &node) { return node.name == "fronts"; };
    EXPECT_EQ(std::ranges::count_if(tree_.nodes(), named), 1);
}

TEST_F(MultifrontalTest, Narrow)
{
    const Matrix a = twigs(kTwigs, kWidth, kStem, 0);
    const Recipe recipe{.amd = false, .costs = kUnmerged, .slack = 0.0};
    Recipe shelved = recipe;
    shelved.grain = twig_grain();
    expect_same(recipe, shelved, a, {});
    const auto solver = made(shelved);
    const Offset leaf = Offset{kWidth + kStem} * (kWidth + kStem);
    EXPECT_EQ(factored(*solver, a).statistics.stack, kTwigs * leaf + Offset{kStem} * kStem);
}

TEST_F(MultifrontalTest, Refused)
{
    const Matrix a = overflowing(kBranches, kBlock);
    auto owned = std::make_unique<Spy>(false);
    const Spy &spy = *owned;
    const auto solver = made({.amd = false, .costs = kUnmerged, .grain = 1}, std::move(owned));
    EXPECT_EQ(factored(*solver, a).claim, Report::Claim::None);
    EXPECT_LE(spy.widest(), 1);
}

TEST_F(MultifrontalTest, Stopped)
{
    record();
    const Matrix a = nested(kBranches, kBlock);
    auto owned = std::make_unique<Spy>(false);
    const Spy &spy = *owned;
    const auto solver =
        made({.amd = false, .costs = kUnmerged, .slack = 0.0, .grain = 1}, std::move(owned));
    ASSERT_NE(factored(*solver, a).claim, Report::Claim::None);
    EXPECT_FALSE(events_.empty());
    const Index first = spy.above(kBlock / 2);
    EXPECT_EQ(solver->factor(a.values(), timing_).claim, Report::Claim::Exact);
    EXPECT_GT(first, 0);
    EXPECT_EQ(spy.above(kBlock / 2), 2 * first);
}
