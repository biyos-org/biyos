#include "linalg/scale/ruiz.hpp"

#include "core/env/env.hpp"
#include "core/env/error.hpp"
#include "core/env/pool.hpp"
#include "core/numbers.hpp"
#include "core/numeric/tolerances.hpp"
#include "core/options/lookup.hpp"
#include "core/options/options.hpp"
#include "entries.hpp"
#include "environment.hpp"
#include "linalg/scale/scale.hpp"
#include "linalg/sparse/block.hpp"
#include "linalg/sparse/matrix.hpp"
#include "linalg/sparse/norms.hpp"
#include "refusal.hpp"
#include "scalings.hpp"
#include "systems.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <limits>
#include <ranges>
#include <span>
#include <string>
#include <vector>

namespace
{

using biyos::Env;
using biyos::ErrorKind;
using biyos::Index;
using biyos::Lookup;
using biyos::Option;
using biyos::Pool;
using biyos::Real;
using biyos::to_size;
using biyos::Tolerances;
using biyos::linalg::Block;
using biyos::linalg::Matrix;
using biyos::linalg::Norms;
using biyos::linalg::Ruiz;
using biyos::linalg::Scale;
using biyos::test::assemble;
using biyos::test::chain;
using biyos::test::dense_of;
using biyos::test::failure;
using biyos::test::linalg_env;
using biyos::test::normal;
using biyos::test::same;
using biyos::test::scaled;
using biyos::test::selected;
using biyos::test::small;
using biyos::test::System;
using biyos::test::unbalanced;
using biyos::test::unprepared;

Matrix zero_row(Real corner)
{
    return assemble(2,
                    {{.row = 0, .column = 0, .value = 0.0},
                     {.row = 1, .column = 0, .value = 0.0},
                     {.row = 1, .column = 1, .value = corner}});
}

Matrix unit()
{
    return assemble(2,
                    {{.row = 0, .column = 0, .value = 1.0},
                     {.row = 1, .column = 0, .value = 0.0},
                     {.row = 1, .column = 1, .value = 1.0}});
}

Matrix extreme()
{
    return assemble(3,
                    {{.row = 0, .column = 0, .value = 1e-300},
                     {.row = 1, .column = 0, .value = 1e300},
                     {.row = 2, .column = 0, .value = 1e-300},
                     {.row = 1, .column = 1, .value = 0.0},
                     {.row = 2, .column = 1, .value = 1e-300},
                     {.row = 2, .column = 2, .value = 0.0}});
}

Matrix underflow()
{
    return assemble(5,
                    {{.row = 0, .column = 0, .value = 0.0},
                     {.row = 1, .column = 0, .value = 1.0},
                     {.row = 1, .column = 1, .value = 0.0},
                     {.row = 2, .column = 1, .value = 100.0},
                     {.row = 2, .column = 2, .value = 0.0},
                     {.row = 3, .column = 3, .value = 0.0},
                     {.row = 4, .column = 3, .value = std::numeric_limits<Real>::denorm_min()},
                     {.row = 4, .column = 4, .value = 1e308}});
}

Matrix denormal()
{
    return assemble(2,
                    {{.row = 0, .column = 0, .value = 1e-310},
                     {.row = 1, .column = 0, .value = 1e-312},
                     {.row = 1, .column = 1, .value = 1e-315}});
}

const Lookup &defaults()
{
    static const Env env;
    static const Lookup lookup(env.options());
    return lookup;
}

int default_sweeps()
{
    return defaults().get_int(Option::ScaleRuizSweeps);
}

Real default_tolerance()
{
    return defaults().get_double(Option::ScaleRuizTol);
}

Ruiz made(int sweeps, Real tolerance)
{
    static Pool pool;
    return {sweeps, tolerance, Norms(pool, 1)};
}

Real chained(int sweeps)
{
    return std::pow(10.0, 1.0 - std::ldexp(1.0, 1 - sweeps));
}

bool close(std::span<const Real> a, std::span<const Real> b)
{
    const Tolerances tolerances(defaults());
    const auto near = [&](Real x, Real y) { return tolerances.approx_equal(x, y); };
    return std::ranges::equal(a, b, near);
}

std::vector<Real> norms_of(const Block &dense, std::span<const Real> d)
{
    std::vector<Real> norms(to_size(dense.rows()), 0.0);
    for (Index i = 0; i < dense.rows(); ++i)
    {
        for (Index j = 0; j < dense.columns(); ++j)
        {
            const Real entry = std::abs(d[to_size(i)] * dense.at(i, j) * d[to_size(j)]);
            norms[to_size(i)] = (std::max)(norms[to_size(i)], entry);
        }
    }
    return norms;
}

bool balanced(std::span<const Real> norms, Real tolerance)
{
    const auto near = [&](Real norm) { return std::abs(norm - 1.0) <= tolerance; };
    return std::ranges::all_of(norms, near);
}

}

TEST(RuizTest, Balanced)
{
    for (const System &system : unbalanced())
    {
        Ruiz ruiz = made(default_sweeps(), default_tolerance());
        const Scale scale = scaled(ruiz, system.matrix);
        EXPECT_TRUE(balanced(norms_of(system.dense, scale.d), default_tolerance()));
    }
}

TEST(RuizTest, Unbalanced)
{
    for (const System &system : unbalanced())
    {
        const std::vector<Real> ones(to_size(system.dense.rows()), 1.0);
        EXPECT_FALSE(balanced(norms_of(system.dense, ones), 0.5));
    }
}

TEST(RuizTest, Exact)
{
    Ruiz ruiz = made(default_sweeps(), default_tolerance());
    EXPECT_TRUE(close(scaled(ruiz, small()).d, std::vector<Real>{0.5, 0.25, 2.0}));
    EXPECT_FALSE(ruiz.capabilities().matching);
    EXPECT_FALSE(ruiz.capabilities().rank);
}

TEST(RuizTest, Sweeps)
{
    for (int sweeps = 1; sweeps <= 5; ++sweeps)
    {
        Ruiz ruiz = made(sweeps, default_tolerance());
        const std::vector<Real> expected{chained(sweeps), 0.1, 0.1};
        EXPECT_TRUE(close(scaled(ruiz, chain()).d, expected));
    }
}

TEST(RuizTest, Tolerance)
{
    Ruiz loose = made(default_sweeps(), 15.0);
    Ruiz tight = made(default_sweeps(), 14.5);
    EXPECT_TRUE(same(scaled(loose, small()).d, std::vector<Real>{1.0, 1.0, 1.0}));
    EXPECT_TRUE(close(scaled(tight, small()).d, std::vector<Real>{0.5, 0.25, 2.0}));
}

TEST(RuizTest, Zero)
{
    Ruiz ruiz = made(default_sweeps(), default_tolerance());
    EXPECT_TRUE(close(scaled(ruiz, zero_row(4.0)).d, std::vector<Real>{1.0, 0.5}));
    scaled(ruiz, unit());
    EXPECT_TRUE(same(unprepared(ruiz, zero_row(1.005)).d, std::vector<Real>{1.0, 1.0}));
}

TEST(RuizTest, Underflow)
{
    Ruiz ruiz = made(default_sweeps(), default_tolerance());
    const Scale scale = scaled(ruiz, underflow());
    const Real lifted = scale.d[3] * std::sqrt(std::numeric_limits<Real>::denorm_min());
    const std::vector<Real> relative{scale.d[0] / chained(default_sweeps()),
                                     scale.d[1] / 0.1,
                                     scale.d[2] / 0.1,
                                     lifted,
                                     scale.d[4] / 1e-154};
    EXPECT_TRUE(close(relative, std::vector<Real>(5, 1.0)));
}

TEST(RuizTest, Extreme)
{
    Ruiz ruiz = made(default_sweeps(), default_tolerance());
    const Scale scale = scaled(ruiz, extreme());
    const std::vector<Real> relative{scale.d[0] / 1e-150, scale.d[1] / 1e-150, scale.d[2] / 1e300};
    EXPECT_TRUE(std::ranges::all_of(scale.d, normal));
    EXPECT_TRUE(close(relative, std::vector<Real>{1.0, 1.0, 1.0}));
}

TEST(RuizTest, Denormal)
{
    Ruiz ruiz = made(default_sweeps(), default_tolerance());
    const Scale scale = scaled(ruiz, denormal());
    EXPECT_TRUE(balanced(norms_of(dense_of(denormal()), scale.d), default_tolerance()));
}

TEST(RuizTest, Unprepared)
{
    Ruiz ruiz = made(default_sweeps(), default_tolerance());
    const auto bare = [&] { unprepared(ruiz, small()); };
    const std::string message = "internal error: ruiz scaling: was not prepared for the matrix";
    EXPECT_EQ(failure(bare, ErrorKind::Internal), message);
    ruiz.prepare(2, 4);
    EXPECT_EQ(failure(bare, ErrorKind::Internal), message);
    ruiz.prepare(4, 4);
    EXPECT_EQ(failure(bare, ErrorKind::Internal), message);
}

TEST(RuizTest, SelectedSweeps)
{
    const auto env = linalg_env();
    env->options().set_int(Option::ScaleRuizSweeps, 2);
    Ruiz ruiz = made(2, default_tolerance());
    EXPECT_TRUE(same(scaled(*selected(*env), chain()).d, scaled(ruiz, chain()).d));
}

TEST(RuizTest, SelectedTolerance)
{
    const auto env = linalg_env();
    env->options().set_double(Option::ScaleRuizTol, 15.0);
    EXPECT_TRUE(same(scaled(*selected(*env), small()).d, std::vector<Real>{1.0, 1.0, 1.0}));
}
