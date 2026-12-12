#include "biyos/biyos.h"
#include "handles.hpp"

#include <gtest/gtest.h>

#include <cmath>
#include <cstddef>
#include <limits>
#include <vector>

namespace
{

using biyos::test::Env;
using biyos::test::Model;

using Indices = std::vector<BIYOS_index>;
using Values = std::vector<double>;

constexpr double kNan = std::numeric_limits<double>::quiet_NaN();
constexpr double kInf = std::numeric_limits<double>::infinity();

void add_records(const Model &model, BIYOS_index n)
{
    const BIYOS_index function = 0;
    const Indices functions(static_cast<std::size_t>(n), function);
    ASSERT_EQ(BIYOS_addvar(model.get(), n, nullptr, nullptr, nullptr, nullptr), BIYOS_OK);
    ASSERT_EQ(BIYOS_addfun(model.get(), 1, nullptr), BIYOS_OK);
    ASSERT_EQ(BIYOS_addcon(model.get(), n, functions.data(), nullptr, nullptr, nullptr), BIYOS_OK);
}

void expect_starts(const Values &found, const Values &wanted)
{
    ASSERT_EQ(found.size(), wanted.size());
    for (std::size_t k = 0; k < found.size(); ++k)
    {
        if (std::isnan(wanted[k]))
        {
            EXPECT_TRUE(std::isnan(found[k])) << "entry " << k;
        }
        else
        {
            EXPECT_EQ(found[k], wanted[k]) << "entry " << k;
        }
    }
}

Values variable_starts(const Model &model, BIYOS_index beg, BIYOS_index end)
{
    Values found(static_cast<std::size_t>(end - beg), 9.0);
    EXPECT_EQ(BIYOS_getvarstartrg(model.get(), beg, end, found.data()), BIYOS_OK);
    return found;
}

Values multiplier_starts(const Model &model, const Indices &indices)
{
    const auto n = static_cast<BIYOS_index>(indices.size());
    Values found(indices.size(), 9.0);
    EXPECT_EQ(BIYOS_getconmulstartsp(model.get(), n, indices.data(), found.data()), BIYOS_OK);
    return found;
}

Values bound_starts(const Model &model, BIYOS_index beg, BIYOS_index end)
{
    Values found(static_cast<std::size_t>(end - beg), 9.0);
    EXPECT_EQ(BIYOS_getvarmulstartrg(model.get(), beg, end, found.data()), BIYOS_OK);
    return found;
}

}

TEST(CApiTest, VariableStart)
{
    const Env env;
    const Model model(env);
    add_records(model, 4);
    expect_starts(variable_starts(model, 0, 4), {kNan, kNan, kNan, kNan});
    const Indices listed{3, 0, 3};
    const Values given{1.0, 2.0, 3.0};
    EXPECT_EQ(BIYOS_setvarstartsp(model.get(), 3, listed.data(), given.data()), BIYOS_OK);
    const Values range{-1.5, -2.5};
    EXPECT_EQ(BIYOS_setvarstartrg(model.get(), 1, 3, range.data()), BIYOS_OK);
    expect_starts(variable_starts(model, 0, 4), {2.0, -1.5, -2.5, 3.0});
    Values found(2, 9.0);
    EXPECT_EQ(BIYOS_getvarstartsp(model.get(), 2, listed.data(), found.data()), BIYOS_OK);
    expect_starts(found, {3.0, 2.0});
    EXPECT_EQ(BIYOS_delvarstartsp(model.get(), 1, listed.data()), BIYOS_OK);
    EXPECT_EQ(BIYOS_delvarstartrg(model.get(), 1, 2), BIYOS_OK);
    expect_starts(variable_starts(model, 0, 4), {2.0, kNan, -2.5, kNan});
    EXPECT_EQ(BIYOS_setvarstartrg(model.get(), 0, 4, nullptr), BIYOS_OK);
    EXPECT_EQ(BIYOS_getvarstartrg(model.get(), 0, 4, nullptr), BIYOS_OK);
    expect_starts(variable_starts(model, 0, 4), {2.0, kNan, -2.5, kNan});
}

TEST(CApiTest, MultiplierStart)
{
    const Env env;
    const Model model(env);
    add_records(model, 3);
    const Values range{4.0, -5.0, 6.0};
    EXPECT_EQ(BIYOS_setconmulstartrg(model.get(), 0, 3, range.data()), BIYOS_OK);
    const Indices listed{1};
    const Values given{-0.25};
    EXPECT_EQ(BIYOS_setconmulstartsp(model.get(), 1, listed.data(), given.data()), BIYOS_OK);
    expect_starts(multiplier_starts(model, {2, 1, 0, 1}), {6.0, -0.25, 4.0, -0.25});
    Values found(3, 9.0);
    EXPECT_EQ(BIYOS_getconmulstartrg(model.get(), 0, 3, found.data()), BIYOS_OK);
    expect_starts(found, {4.0, -0.25, 6.0});
    EXPECT_EQ(BIYOS_delconmulstartsp(model.get(), 1, listed.data()), BIYOS_OK);
    expect_starts(multiplier_starts(model, {0, 1, 2}), {4.0, kNan, 6.0});
    EXPECT_EQ(BIYOS_delconmulstartrg(model.get(), 0, 3), BIYOS_OK);
    expect_starts(multiplier_starts(model, {0, 1, 2}), {kNan, kNan, kNan});
}

TEST(CApiTest, VariableMultiplierStart)
{
    const Env env;
    const Model model(env);
    add_records(model, 4);
    expect_starts(bound_starts(model, 0, 4), {kNan, kNan, kNan, kNan});
    const Indices listed{3, 0, 3};
    const Values given{1.0, -2.0, -3.0};
    EXPECT_EQ(BIYOS_setvarmulstartsp(model.get(), 3, listed.data(), given.data()), BIYOS_OK);
    const Values range{0.5, -0.0};
    EXPECT_EQ(BIYOS_setvarmulstartrg(model.get(), 1, 3, range.data()), BIYOS_OK);
    expect_starts(bound_starts(model, 0, 4), {-2.0, 0.5, -0.0, -3.0});
    expect_starts(variable_starts(model, 0, 4), {kNan, kNan, kNan, kNan});
    expect_starts(multiplier_starts(model, {0, 1, 2, 3}), {kNan, kNan, kNan, kNan});
    Values found(2, 9.0);
    EXPECT_EQ(BIYOS_getvarmulstartsp(model.get(), 2, listed.data(), found.data()), BIYOS_OK);
    expect_starts(found, {-3.0, -2.0});
    EXPECT_EQ(BIYOS_delvarmulstartsp(model.get(), 1, listed.data()), BIYOS_OK);
    EXPECT_EQ(BIYOS_delvarmulstartrg(model.get(), 1, 2), BIYOS_OK);
    expect_starts(bound_starts(model, 0, 4), {-2.0, kNan, -0.0, kNan});
    EXPECT_EQ(BIYOS_setvarmulstartrg(model.get(), 0, 4, nullptr), BIYOS_OK);
    EXPECT_EQ(BIYOS_getvarmulstartrg(model.get(), 0, 4, nullptr), BIYOS_OK);
    expect_starts(bound_starts(model, 0, 4), {-2.0, kNan, -0.0, kNan});
}

TEST(CApiTest, StartCopy)
{
    const Env env;
    const Model model(env);
    add_records(model, 2);
    const Values values{1.0, 2.0};
    EXPECT_EQ(BIYOS_setvarstartrg(model.get(), 0, 2, values.data()), BIYOS_OK);
    EXPECT_EQ(BIYOS_setconmulstartrg(model.get(), 1, 2, values.data()), BIYOS_OK);
    EXPECT_EQ(BIYOS_setvarmulstartrg(model.get(), 0, 1, values.data() + 1), BIYOS_OK);
    const Model copy(env, model);
    expect_starts(bound_starts(copy, 0, 2), {2.0, kNan});
    expect_starts(variable_starts(copy, 0, 2), {1.0, 2.0});
    expect_starts(multiplier_starts(copy, {0, 1}), {kNan, 1.0});
    const Indices deleted{0};
    EXPECT_EQ(BIYOS_delvarsp(model.get(), 1, deleted.data(), nullptr), BIYOS_OK);
    expect_starts(variable_starts(model, 0, 1), {2.0});
    expect_starts(bound_starts(model, 0, 1), {kNan});
    expect_starts(variable_starts(copy, 0, 2), {1.0, 2.0});
    expect_starts(bound_starts(copy, 0, 2), {2.0, kNan});
}

TEST(CApiTest, StartRefused)
{
    const Env env;
    const Model model(env);
    add_records(model, 2);
    const Indices listed{0, 1};
    const Values bad{1.0, kNan};
    const Values infinite{BIYOS_INF};
    const double value = 1.0;
    EXPECT_EQ(BIYOS_setvarstartsp(nullptr, 1, listed.data(), &value), BIYOS_ERR_BADARG);
    EXPECT_EQ(BIYOS_setvarstartsp(model.get(), -1, listed.data(), &value), BIYOS_ERR_BADARG);
    EXPECT_EQ(env.message(), "invalid argument: argument 'n': -1 is negative");
    EXPECT_EQ(BIYOS_setvarstartsp(model.get(), 2, listed.data(), bad.data()), BIYOS_ERR_BADARG);
    EXPECT_EQ(env.message(), "invalid argument: variable 1: start is NaN");
    EXPECT_EQ(BIYOS_setconmulstartrg(model.get(), 1, 2, infinite.data()), BIYOS_ERR_BADARG);
    EXPECT_EQ(env.message(), "invalid argument: constraint 1: multiplier start is infinity");
    EXPECT_EQ(BIYOS_setconmulstartrg(model.get(), 1, 3, &value), BIYOS_ERR_BADARG);
    EXPECT_EQ(BIYOS_getvarstartrg(model.get(), 2, 1, nullptr), BIYOS_ERR_BADARG);
    EXPECT_EQ(BIYOS_getconmulstartsp(model.get(), 1, nullptr, nullptr), BIYOS_ERR_BADARG);
    const Indices unknown{2};
    EXPECT_EQ(BIYOS_delvarstartsp(model.get(), 1, unknown.data()), BIYOS_ERR_BADARG);
    EXPECT_EQ(env.message(), "invalid argument: variable 2: unknown");
    EXPECT_EQ(BIYOS_delconmulstartrg(model.get(), -1, 1), BIYOS_ERR_BADARG);
    EXPECT_EQ(BIYOS_setvarmulstartsp(nullptr, 1, listed.data(), &value), BIYOS_ERR_BADARG);
    EXPECT_EQ(BIYOS_setvarmulstartsp(model.get(), 2, listed.data(), bad.data()), BIYOS_ERR_BADARG);
    EXPECT_EQ(env.message(), "invalid argument: variable 1: multiplier start is NaN");
    const Values minus{-kInf};
    EXPECT_EQ(BIYOS_setvarmulstartrg(model.get(), 0, 1, minus.data()), BIYOS_ERR_BADARG);
    EXPECT_EQ(env.message(), "invalid argument: variable 0: multiplier start is minus infinity");
    EXPECT_EQ(BIYOS_setvarmulstartsp(model.get(), 1, unknown.data(), &value), BIYOS_ERR_BADARG);
    EXPECT_EQ(env.message(), "invalid argument: variable 2: unknown");
    EXPECT_EQ(BIYOS_setvarmulstartrg(model.get(), 1, 3, &value), BIYOS_ERR_BADARG);
    EXPECT_EQ(BIYOS_getvarmulstartrg(model.get(), 2, 1, nullptr), BIYOS_ERR_BADARG);
    EXPECT_EQ(BIYOS_getvarmulstartsp(model.get(), 1, nullptr, nullptr), BIYOS_ERR_BADARG);
    EXPECT_EQ(BIYOS_delvarmulstartsp(model.get(), 1, unknown.data()), BIYOS_ERR_BADARG);
    EXPECT_EQ(BIYOS_delvarmulstartrg(model.get(), 0, 3), BIYOS_ERR_BADARG);
    expect_starts(bound_starts(model, 0, 2), {kNan, kNan});
    expect_starts(variable_starts(model, 0, 2), {kNan, kNan});
    expect_starts(multiplier_starts(model, {0, 1}), {kNan, kNan});
}
