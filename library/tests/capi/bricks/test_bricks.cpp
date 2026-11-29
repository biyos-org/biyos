#include "entered.hpp"
#include "tally.hpp"
#include "tally_table.hpp"

#include "biyos/biyos.h"
#include "capi/bricks/bricks.hpp"
#include "capi/utils/firewall.hpp"
#include "capi/utils/table.hpp"
#include "core/env/env.hpp"
#include "core/options/lookup.hpp"

#include <gtest/gtest.h>

#include <array>
#include <cstddef>
#include <memory>
#include <string>

namespace
{

using biyos::Env;
using biyos::Lookup;
using biyos::capi::add_brick;
using biyos::capi::guard;
using biyos::capi::kWord;
using biyos::capi::remove_brick;
using biyos::test::count_positive;
using biyos::test::entered;
using biyos::test::prepare_nothing;
using biyos::test::Tally;
using biyos::test::tally_env;
using biyos::test::TallyTable;
using biyos::test::UserTally;

struct Script
{
    int code = 0;
    std::size_t prepared = 0;
};

int scripted_count(void *data, const int *, std::size_t, std::size_t *found)
{
    *found = 1;
    return static_cast<Script *>(data)->code;
}

int scripted_prepare(void *data, std::size_t most)
{
    static_cast<Script *>(data)->prepared = most;
    return static_cast<Script *>(data)->code;
}

constexpr const char *kUser = "user";

constexpr TallyTable kScripted{
    .size = sizeof(TallyTable),
    .count = scripted_count,
    .prepare = scripted_prepare,
};

BIYOS_status added(Env &env, const TallyTable *table, void *data)
{
    return entered<add_brick<UserTally>>(env, kUser, table, data);
}

std::unique_ptr<Tally> made(const Env &env)
{
    return env.registry().make<Tally>(kUser, Lookup(env.options()));
}

}

TEST(TableTest, Current)
{
    const auto env = tally_env();
    Script script;
    ASSERT_EQ(added(*env, &kScripted, &script), BIYOS_OK);
    const auto brick = made(*env);
    brick->prepare(4);
    EXPECT_EQ(script.prepared, 4U);
    const std::array values{1, -1};
    EXPECT_EQ(brick->count(values), 1U);
}

TEST(TableTest, Older)
{
    const auto env = tally_env();
    Script script;
    TallyTable table = kScripted;
    table.size = UserTally::kFirst;
    ASSERT_EQ(added(*env, &table, &script), BIYOS_OK);
    made(*env)->prepare(4);
    EXPECT_EQ(script.prepared, 0U);
}

TEST(TableTest, Newer)
{
    struct Grown
    {
        TallyTable table;
        int (*later)(void *);
    };
    const auto env = tally_env();
    Script script;
    Grown grown{.table = kScripted, .later = nullptr};
    grown.table.size = sizeof(Grown);
    ASSERT_EQ(added(*env, &grown.table, &script), BIYOS_OK);
    made(*env)->prepare(4);
    EXPECT_EQ(script.prepared, 4U);
}

TEST(TableTest, Smaller)
{
    const auto env = tally_env();
    TallyTable table = kScripted;
    table.size = UserTally::kFirst - 1;
    EXPECT_EQ(added(*env, &table, nullptr), BIYOS_ERR_BADARG);
    EXPECT_EQ(env->registry().names<Tally>().size(), 2U);
}

TEST(TableTest, Partway)
{
    const auto env = tally_env();
    TallyTable table = kScripted;
    table.size = UserTally::kFirst + kWord / 2;
    EXPECT_EQ(added(*env, &table, nullptr), BIYOS_ERR_BADARG);
    const std::string size = std::to_string(table.size);
    EXPECT_EQ(std::string(env->last_error().text),
              "invalid argument: argument 'table': has size " + size + ", ending inside a member");
}

TEST(TableTest, NullTable)
{
    const auto env = tally_env();
    EXPECT_EQ(added(*env, nullptr, nullptr), BIYOS_ERR_BADARG);
    EXPECT_STREQ(env->last_error().text, "invalid argument: argument 'table': is null");
}

TEST(TableTest, Required)
{
    const auto env = tally_env();
    TallyTable table = kScripted;
    table.count = nullptr;
    EXPECT_EQ(added(*env, &table, nullptr), BIYOS_ERR_BADARG);
    EXPECT_STREQ(env->last_error().text, "invalid argument: argument 'count': is null");
}

TEST(TableTest, NullName)
{
    const auto env = tally_env();
    EXPECT_EQ(entered<add_brick<UserTally>>(*env, nullptr, &kScripted, nullptr), BIYOS_ERR_BADARG);
}

TEST(TableTest, Duplicate)
{
    const auto env = tally_env();
    EXPECT_EQ(entered<add_brick<UserTally>>(*env, "scan", &kScripted, nullptr), BIYOS_ERR_BADARG);
    EXPECT_STREQ(env->last_error().text,
                 "invalid argument: tally brick 'scan': is already registered");
}

TEST(TableTest, Failure)
{
    const auto env = tally_env();
    Script script{.code = -2};
    ASSERT_EQ(added(*env, &kScripted, &script), BIYOS_OK);
    const auto brick = made(*env);
    const auto run = [&] { brick->prepare(3); };
    EXPECT_EQ(guard(env->stream(), run), BIYOS_ERR_BRICK);
    EXPECT_STREQ(env->last_error().text, "brick: tally brick 'user': prepare returned -2");
}

TEST(TableTest, Positive)
{
    const auto env = tally_env();
    Script script{.code = 1};
    ASSERT_EQ(added(*env, &kScripted, &script), BIYOS_OK);
    const auto brick = made(*env);
    const std::array values{1};
    const auto run = [&] { brick->count(values); };
    EXPECT_EQ(guard(env->stream(), run), BIYOS_ERR_BRICK);
    EXPECT_STREQ(env->last_error().text, "brick: tally brick 'user': count returned 1");
}

TEST(TableTest, Data)
{
    const auto env = tally_env();
    Script script;
    ASSERT_EQ(added(*env, &kScripted, &script), BIYOS_OK);
    made(*env)->prepare(5);
    made(*env)->prepare(6);
    EXPECT_EQ(script.prepared, 6U);
}

TEST(TableTest, Remove)
{
    const auto env = tally_env();
    ASSERT_EQ(added(*env, &kScripted, nullptr), BIYOS_OK);
    EXPECT_EQ(entered<remove_brick<Tally>>(*env, kUser), BIYOS_OK);
    EXPECT_EQ(entered<remove_brick<Tally>>(*env, kUser), BIYOS_ERR_BADARG);
}

TEST(TableTest, Native)
{
    const auto env = tally_env();
    EXPECT_EQ(entered<remove_brick<Tally>>(*env, "scan"), BIYOS_ERR_BADARG);
    EXPECT_STREQ(env->last_error().text,
                 "invalid argument: tally brick 'scan': is native, not removable");
}

TEST(TableTest, Plain)
{
    const auto env = tally_env();
    const TallyTable table{
        .size = sizeof(TallyTable),
        .count = count_positive,
        .prepare = prepare_nothing,
    };
    ASSERT_EQ(added(*env, &table, nullptr), BIYOS_OK);
    const std::array values{3, 0, -2, 5};
    EXPECT_EQ(made(*env)->count(values), 2U);
}
