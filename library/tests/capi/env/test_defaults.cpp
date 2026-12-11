#include "biyos/biyos.h"
#include "core/options/options.hpp"
#include "handles.hpp"
#include "messages.hpp"

#include <gtest/gtest.h>

#include <bit>
#include <cstdint>
#include <initializer_list>
#include <limits>
#include <string>
#include <string_view>

using biyos::OptionKind;
using biyos::test::Env;
using biyos::test::kArgument;
using biyos::test::kOption;

namespace
{

constexpr std::string_view kNullVal = "invalid argument: argument 'val': is null";

void expect_bool(const Env &env, BIYOS_int opt)
{
    BIYOS_int found = -1;
    BIYOS_int fresh = -2;
    EXPECT_EQ(BIYOS_getoptbooldflt(env.get(), opt, &found), BIYOS_OK);
    EXPECT_EQ(BIYOS_getenvboolopt(env.get(), opt, &fresh), BIYOS_OK);
    EXPECT_EQ(found, fresh) << opt;
}

void expect_int(const Env &env, BIYOS_int opt)
{
    BIYOS_int found = -1;
    BIYOS_int fresh = -2;
    EXPECT_EQ(BIYOS_getoptintdflt(env.get(), opt, &found), BIYOS_OK);
    EXPECT_EQ(BIYOS_getenvintopt(env.get(), opt, &fresh), BIYOS_OK);
    EXPECT_EQ(found, fresh) << opt;
}

void expect_double(const Env &env, BIYOS_int opt)
{
    BIYOS_real found = -1.0;
    BIYOS_real fresh = -2.0;
    EXPECT_EQ(BIYOS_getoptdbldflt(env.get(), opt, &found), BIYOS_OK);
    EXPECT_EQ(BIYOS_getenvdblopt(env.get(), opt, &fresh), BIYOS_OK);
    EXPECT_EQ(std::bit_cast<std::uint64_t>(found), std::bit_cast<std::uint64_t>(fresh)) << opt;
}

void expect_string(const Env &env, BIYOS_int opt)
{
    const char *found = nullptr;
    const char *fresh = nullptr;
    EXPECT_EQ(BIYOS_getoptstrdflt(env.get(), opt, &found), BIYOS_OK);
    EXPECT_EQ(BIYOS_getenvstropt(env.get(), opt, &fresh), BIYOS_OK);
    ASSERT_NE(found, nullptr);
    EXPECT_EQ(std::string_view(found), std::string_view(fresh)) << opt;
}

void expect_refused(const Env &env, BIYOS_int opt)
{
    BIYOS_int number = 0;
    BIYOS_real value = 0.0;
    const char *text = nullptr;
    EXPECT_EQ(BIYOS_getoptbooldflt(env.get(), opt, &number), BIYOS_ERR_BADARG);
    EXPECT_EQ(BIYOS_getoptintdflt(env.get(), opt, &number), BIYOS_ERR_BADARG);
    EXPECT_EQ(BIYOS_getoptdbldflt(env.get(), opt, &value), BIYOS_ERR_BADARG);
    EXPECT_EQ(BIYOS_getoptstrdflt(env.get(), opt, &text), BIYOS_ERR_BADARG);
}

void expect_flags(const Env &env, BIYOS_int opt)
{
    BIYOS_mask on = ~BIYOS_mask{0};
    BIYOS_mask off = ~BIYOS_mask{0};
    EXPECT_EQ(BIYOS_getoptflgdflt(env.get(), opt, &on, &off), BIYOS_OK);
    EXPECT_EQ(on & off, 0U) << opt;
}

void expect_no_parts(const Env &env, BIYOS_int opt)
{
    BIYOS_mask on = 0;
    BIYOS_mask off = 0;
    EXPECT_EQ(BIYOS_getoptflgdflt(env.get(), opt, &on, &off), BIYOS_ERR_BADARG);
}

void expect_default(const Env &env, BIYOS_int opt)
{
    BIYOS_int kind = 0;
    ASSERT_EQ(BIYOS_getoptknd(env.get(), opt, &kind), BIYOS_OK);
    switch (static_cast<OptionKind>(kind))
    {
    case OptionKind::Bool:
        expect_bool(env, opt);
        expect_no_parts(env, opt);
        break;
    case OptionKind::Int:
    case OptionKind::Enum:
        expect_int(env, opt);
        expect_no_parts(env, opt);
        break;
    case OptionKind::Double:
        expect_double(env, opt);
        expect_no_parts(env, opt);
        break;
    case OptionKind::String:
        expect_string(env, opt);
        expect_no_parts(env, opt);
        break;
    case OptionKind::Flags:
        expect_refused(env, opt);
        expect_flags(env, opt);
        break;
    }
}

std::uint64_t bits_of(BIYOS_real value)
{
    return std::bit_cast<std::uint64_t>(value);
}

}

TEST(CApiTest, OptionDefaults)
{
    const Env env;
    BIYOS_int n = 0;
    ASSERT_EQ(BIYOS_getnopt(env.get(), &n), BIYOS_OK);
    for (BIYOS_int opt = 1; opt <= n; ++opt)
    {
        expect_default(env, opt);
    }
}

TEST(CApiTest, DefaultKept)
{
    const Env env;
    BIYOS_int seed = -1;
    BIYOS_int checking = 0;
    ASSERT_EQ(BIYOS_setenvintopt(env.get(), BIYOS_OPT_SEED, 42), BIYOS_OK);
    ASSERT_EQ(BIYOS_setenvintopt(env.get(), BIYOS_OPT_CHK, BIYOS_CHK_FULL), BIYOS_OK);
    EXPECT_EQ(BIYOS_getoptintdflt(env.get(), BIYOS_OPT_SEED, &seed), BIYOS_OK);
    EXPECT_EQ(seed, 0);
    EXPECT_EQ(BIYOS_getoptintdflt(env.get(), BIYOS_OPT_CHK, &checking), BIYOS_OK);
    EXPECT_EQ(checking, BIYOS_CHK_CHEAP);
}

TEST(CApiTest, OptionRanges)
{
    const Env env;
    BIYOS_int lower = -1;
    BIYOS_int upper = 0;
    BIYOS_real least = -1.0;
    BIYOS_real most = 0.0;
    EXPECT_EQ(BIYOS_getoptintbnd(env.get(), BIYOS_OPT_SEED, &lower, &upper), BIYOS_OK);
    EXPECT_EQ(lower, 0);
    EXPECT_EQ(upper, (std::numeric_limits<std::int32_t>::max)());
    EXPECT_EQ(BIYOS_getoptdblbnd(env.get(), BIYOS_OPT_MAXTIME, &least, &most), BIYOS_OK);
    EXPECT_EQ(bits_of(least), bits_of(0.0));
    EXPECT_EQ(bits_of(most), bits_of(BIYOS_INF));
}

TEST(CApiTest, RangeKinds)
{
    const Env env;
    BIYOS_int lower = -1;
    BIYOS_int upper = -1;
    BIYOS_real least = -1.0;
    BIYOS_real most = -1.0;
    EXPECT_EQ(BIYOS_getoptintbnd(env.get(), BIYOS_OPT_MAXTIME, &lower, &upper), BIYOS_ERR_BADARG);
    EXPECT_EQ(env.message(), std::string(kOption) + "'maxtime': is a double, not an int");
    EXPECT_EQ(BIYOS_getoptintbnd(env.get(), BIYOS_OPT_CHK, &lower, &upper), BIYOS_ERR_BADARG);
    EXPECT_EQ(env.message(), std::string(kOption) + "'checking': is an enum, not an int");
    EXPECT_EQ(BIYOS_getoptdblbnd(env.get(), BIYOS_OPT_SEED, &least, &most), BIYOS_ERR_BADARG);
    EXPECT_EQ(env.message(), std::string(kOption) + "'seed': is an int, not a double");
    EXPECT_EQ(lower, -1);
    EXPECT_EQ(upper, -1);
    EXPECT_EQ(bits_of(least), bits_of(-1.0));
    EXPECT_EQ(bits_of(most), bits_of(-1.0));
}

TEST(CApiTest, DefaultKinds)
{
    const Env env;
    BIYOS_int number = -1;
    BIYOS_real value = -1.0;
    const char *text = nullptr;
    BIYOS_mask on = 7;
    BIYOS_mask off = 7;
    EXPECT_EQ(BIYOS_getoptbooldflt(env.get(), BIYOS_OPT_SEED, &number), BIYOS_ERR_BADARG);
    EXPECT_EQ(env.message(), std::string(kOption) + "'seed': is an int, not a bool");
    EXPECT_EQ(BIYOS_getoptintdflt(env.get(), BIYOS_OPT_REPRO, &number), BIYOS_ERR_BADARG);
    EXPECT_EQ(env.message(), std::string(kOption) + "'repro': is a string, not an int");
    EXPECT_EQ(BIYOS_getoptdbldflt(env.get(), BIYOS_OPT_PRESOLVE, &value), BIYOS_ERR_BADARG);
    EXPECT_EQ(env.message(), std::string(kOption) + "'presolve': is a bool, not a double");
    EXPECT_EQ(BIYOS_getoptstrdflt(env.get(), BIYOS_OPT_CHK, &text), BIYOS_ERR_BADARG);
    EXPECT_EQ(env.message(), std::string(kOption) + "'checking': is an enum, not a string");
    EXPECT_EQ(BIYOS_getoptflgdflt(env.get(), BIYOS_OPT_SEED, &on, &off), BIYOS_ERR_BADARG);
    EXPECT_EQ(env.message(), std::string(kOption) + "'seed': is an int, not flags");
    EXPECT_EQ(number, -1);
    EXPECT_EQ(on, 7U);
    EXPECT_EQ(off, 7U);
    EXPECT_EQ(bits_of(value), bits_of(-1.0));
    EXPECT_EQ(text, nullptr);
}

TEST(CApiTest, DefaultIds)
{
    const Env env;
    BIYOS_int n = 0;
    ASSERT_EQ(BIYOS_getnopt(env.get(), &n), BIYOS_OK);
    for (const BIYOS_int opt : {0, n + 1})
    {
        const std::string message = std::string(kOption) + std::to_string(opt) + ": unknown";
        BIYOS_int number = 0;
        BIYOS_real value = 0.0;
        const char *text = nullptr;
        BIYOS_mask mask = 0;
        EXPECT_EQ(BIYOS_getoptbooldflt(env.get(), opt, &number), BIYOS_ERR_BADARG);
        EXPECT_EQ(env.message(), message);
        EXPECT_EQ(BIYOS_getoptintdflt(env.get(), opt, &number), BIYOS_ERR_BADARG);
        EXPECT_EQ(env.message(), message);
        EXPECT_EQ(BIYOS_getoptdbldflt(env.get(), opt, &value), BIYOS_ERR_BADARG);
        EXPECT_EQ(env.message(), message);
        EXPECT_EQ(BIYOS_getoptstrdflt(env.get(), opt, &text), BIYOS_ERR_BADARG);
        EXPECT_EQ(env.message(), message);
        EXPECT_EQ(BIYOS_getoptintbnd(env.get(), opt, &number, &number), BIYOS_ERR_BADARG);
        EXPECT_EQ(env.message(), message);
        EXPECT_EQ(BIYOS_getoptdblbnd(env.get(), opt, &value, &value), BIYOS_ERR_BADARG);
        EXPECT_EQ(env.message(), message);
        EXPECT_EQ(BIYOS_getoptflgdflt(env.get(), opt, &mask, &mask), BIYOS_ERR_BADARG);
        EXPECT_EQ(env.message(), message);
        EXPECT_EQ(mask, 0U);
        EXPECT_EQ(number, 0);
        EXPECT_EQ(bits_of(value), bits_of(0.0));
        EXPECT_EQ(text, nullptr);
    }
}

TEST(CApiTest, DefaultNulls)
{
    const Env env;
    BIYOS_int number = 0;
    BIYOS_real value = 0.0;
    EXPECT_EQ(BIYOS_getoptbooldflt(env.get(), BIYOS_OPT_PRESOLVE, nullptr), BIYOS_ERR_BADARG);
    EXPECT_EQ(env.message(), kNullVal);
    EXPECT_EQ(BIYOS_getoptintdflt(env.get(), BIYOS_OPT_SEED, nullptr), BIYOS_ERR_BADARG);
    EXPECT_EQ(env.message(), kNullVal);
    EXPECT_EQ(BIYOS_getoptdbldflt(env.get(), BIYOS_OPT_MAXTIME, nullptr), BIYOS_ERR_BADARG);
    EXPECT_EQ(env.message(), kNullVal);
    EXPECT_EQ(BIYOS_getoptstrdflt(env.get(), BIYOS_OPT_REPRO, nullptr), BIYOS_ERR_BADARG);
    EXPECT_EQ(env.message(), kNullVal);
    EXPECT_EQ(BIYOS_getoptintbnd(env.get(), BIYOS_OPT_SEED, nullptr, &number), BIYOS_ERR_BADARG);
    EXPECT_EQ(env.message(), std::string(kArgument) + "'lb': is null");
    EXPECT_EQ(BIYOS_getoptintbnd(env.get(), BIYOS_OPT_SEED, &number, nullptr), BIYOS_ERR_BADARG);
    EXPECT_EQ(env.message(), std::string(kArgument) + "'ub': is null");
    EXPECT_EQ(BIYOS_getoptdblbnd(env.get(), BIYOS_OPT_MAXTIME, nullptr, &value), BIYOS_ERR_BADARG);
    EXPECT_EQ(env.message(), std::string(kArgument) + "'lb': is null");
    EXPECT_EQ(BIYOS_getoptdblbnd(env.get(), BIYOS_OPT_MAXTIME, &value, nullptr), BIYOS_ERR_BADARG);
    EXPECT_EQ(env.message(), std::string(kArgument) + "'ub': is null");
    EXPECT_EQ(BIYOS_getoptintdflt(nullptr, BIYOS_OPT_SEED, &number), BIYOS_ERR_BADARG);
    EXPECT_EQ(number, 0);
    EXPECT_EQ(bits_of(value), bits_of(0.0));
}
