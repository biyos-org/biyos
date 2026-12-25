#include "bases.hpp"
#include "core/numbers.hpp"
#include "core/numeric/tolerances.hpp"
#include "programs.hpp"
#include "ready.hpp"
#include "simplex/basis/basis.hpp"
#include "simplex/basis/factor.hpp"
#include "simplex/enclosure.hpp"
#include "simplex/form/form.hpp"

#include <gtest/gtest.h>

#include <cmath>
#include <cstddef>
#include <limits>
#include <numeric>
#include <span>
#include <vector>

namespace
{

using biyos::Index;
using biyos::Noisy;
using biyos::Real;
using biyos::to_index;
using biyos::simplex::Basis;
using biyos::simplex::Enclosure;
using biyos::simplex::Form;
using biyos::simplex::Next;
using biyos::test::basis_with;
using biyos::test::exactly;
using biyos::test::form_of;
using biyos::test::kPositive;
using biyos::test::kUnbounded;
using biyos::test::Program;
using biyos::test::Ready;

using Reals = std::vector<Real>;

constexpr Real kEdge = 0x1p10;
constexpr Real kSlip = 0x1p-30;
const Program::Range kUnit{.lower = 0.0, .upper = 1.0};

Program steep(const Program::Range &range)
{
    return {.variables = {{.cost = 0.0, .range = range, .column = {{0, 1.0}}},
                          {.cost = 0.0, .range = range, .column = {{1, kEdge}, {2, kEdge + 1.0}}},
                          {.cost = 0.0, .range = range, .column = {{1, kEdge - 1.0}, {2, kEdge}}},
                          {.cost = 0.0, .range = range, .column = {{1, 1.0}, {2, -1.0}}}},
            .rows = {{.range = kUnit}, {.range = exactly(1.0)}, {.range = exactly(1.0)}}};
}

Program lone(Real pivot)
{
    return {.variables = {{.cost = 0.0, .range = kUnbounded, .column = {{0, 1.0}}},
                          {.cost = 0.0, .range = kUnbounded, .column = {{1, pivot}}}},
            .rows = {{.range = exactly(0.0)}, {.range = exactly(0.0)}}};
}

Program chain(Real pivot)
{
    return {.variables = {{.cost = 0.0, .range = kUnbounded, .column = {{0, 1.0}}},
                          {.cost = 0.0, .range = kUnbounded, .column = {{1, 1.0}}},
                          {.cost = 0.0, .range = kUnbounded, .column = {{1, 0.25}, {2, pivot}}}},
            .rows = {{.range = exactly(0.0)}, {.range = exactly(0.0)}, {.range = exactly(0.0)}}};
}

Basis leading(const Program &program)
{
    const Index rows = to_index(program.rows.size());
    const Index columns = to_index(program.variables.size());
    std::vector<Index> basics(program.rows.size());
    std::iota(basics.begin(), basics.end(), 0);
    return basis_with(rows, columns + rows, basics);
}

void expect_encloses(std::span<const Noisy> entries, const Reals &exact)
{
    ASSERT_EQ(entries.size(), exact.size());
    for (std::size_t j = 0; j < exact.size(); ++j)
    {
        const Real gap = std::abs(entries[j].value - exact[j]);
        EXPECT_LE(gap, entries[j].noise) << j;
        EXPECT_LE(entries[j].noise, 2.0 * gap) << j;
    }
}

struct Weighed
{
    Weighed(const Program &program, const Program &factored, const Reals &y)
        : ready(factored, leading(factored)), form(form_of(program)), enclosure(form)
    {
        enclosure.weigh(ready.run.basis, form.bounds, y, 0);
        enclosure.pin();
        next = enclosure.close(ready.run);
    }

    Ready ready;
    Form form;
    Enclosure enclosure;
    Next next = Next::Reject;
};

}

TEST(EnclosureTest, Weights)
{
    Ready ready(steep(kPositive), basis_with(3, 7, {0, 1, 2}));
    Enclosure enclosure(ready.form);
    const Real low = -(2.0 * kEdge + 1.0) * kSlip;
    const Real high = (2.0 * kEdge - 1.0) * kSlip;
    enclosure.weigh(ready.run.basis, ready.form.bounds, Reals{1.0, low, high}, 0);
    EXPECT_EQ(enclosure.entries()[1].value, -kSlip);
    EXPECT_EQ(enclosure.entries()[2].value, kSlip);
    enclosure.pin();
    EXPECT_EQ(enclosure.close(ready.run), Next::Continue);
    EXPECT_TRUE(enclosure.known());
    expect_encloses(enclosure.entries(), {1.0, 0.0, 0.0, 0.0, -1.0, 0.0, 0.0});
}

TEST(EnclosureTest, Direction)
{
    Ready ready(steep(kPositive), basis_with(3, 7, {4, 1, 2}));
    Enclosure enclosure(ready.form);
    const Real first = 1.0 - 2.0 * kEdge;
    const Real second = 1.0 + 2.0 * kEdge;
    const Reals x{kSlip, first * (1.0 - kSlip), second * (1.0 - kSlip), 1.0, 0.0, 0.0, 0.0};
    enclosure.place(ready.run.basis, x);
    EXPECT_EQ(enclosure.entries()[5].value, kSlip);
    EXPECT_EQ(enclosure.entries()[6].value, -kSlip);
    enclosure.pin();
    EXPECT_EQ(enclosure.close(ready.run), Next::Continue);
    EXPECT_TRUE(enclosure.known());
    expect_encloses(enclosure.entries(), {kSlip, first, second, 1.0, kSlip, 0.0, 0.0});
}

TEST(EnclosureTest, Finite)
{
    Ready ready(steep(kUnit), basis_with(3, 7, {0, 1, 2}));
    Enclosure enclosure(ready.form);
    enclosure.weigh(ready.run.basis, ready.form.bounds, Reals{1.0, kSlip, 0.0}, 0);
    enclosure.pin();
    EXPECT_EQ(enclosure.close(ready.run), Next::Continue);
    EXPECT_TRUE(enclosure.known());
    EXPECT_EQ(enclosure.entries()[1].value, kEdge * kSlip);
    EXPECT_EQ(enclosure.entries()[1].noise, 0.0);
    EXPECT_EQ(enclosure.entries()[5].value, -kSlip);
    EXPECT_EQ(enclosure.entries()[5].noise, 0.0);
}

TEST(EnclosureTest, Inexact)
{
    const Weighed half(lone(0.5), lone(1.0), {1.0, kSlip});
    EXPECT_EQ(half.next, Next::Continue);
    EXPECT_TRUE(half.enclosure.known());
    expect_encloses(half.enclosure.entries(), {1.0, 0.0, -1.0, 0.0});
}

TEST(EnclosureTest, Chained)
{
    const Weighed half(chain(0.5), chain(1.0), {1.0, kSlip, -0.5 * kSlip});
    EXPECT_EQ(half.next, Next::Continue);
    EXPECT_TRUE(half.enclosure.known());
    expect_encloses(half.enclosure.entries(), {1.0, 0.0, 0.0, -1.0, 0.0, 0.0});
}

TEST(EnclosureTest, Unknown)
{
    for (const Real pivot : {2.0, 4.0})
    {
        const Weighed steeper(lone(pivot), lone(1.0), {1.0, kSlip});
        EXPECT_EQ(steeper.next, Next::Continue);
        EXPECT_FALSE(steeper.enclosure.known());
        EXPECT_TRUE(Weighed(lone(pivot), lone(1.0), {1.0, 0.0}).enclosure.known());
    }
}

TEST(EnclosureTest, Overflow)
{
    const Real last = (std::numeric_limits<Real>::max)();
    EXPECT_FALSE(Weighed(lone(1.0), lone(1.0), {1.0, last}).enclosure.known());
}

TEST(EnclosureTest, Interrupted)
{
    Ready ready(lone(1.0), basis_with(2, 4, {0, 1}));
    Enclosure enclosure(ready.form);
    ready.setting.env.interrupt().request();
    enclosure.weigh(ready.run.basis, ready.form.bounds, Reals{1.0, kSlip}, 0);
    enclosure.pin();
    EXPECT_EQ(enclosure.close(ready.run), Next::Continue);
    EXPECT_FALSE(enclosure.known());
}
