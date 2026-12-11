#include "biyos/biyos.h"
#include "core/options/options.hpp"
#include "handles.hpp"
#include "messages.hpp"

#include <gtest/gtest.h>

#include <array>
#include <cstddef>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

using biyos::OptionKind;
using biyos::test::Env;
using biyos::test::kArgument;
using biyos::test::kOption;

namespace
{

using Values = std::vector<std::pair<BIYOS_int, std::string>>;

Values values_of(const Env &env, BIYOS_int opt)
{
    BIYOS_index n = -1;
    EXPECT_EQ(BIYOS_getnoptval(env.get(), opt, &n), BIYOS_OK);
    std::vector<BIYOS_int> numbers(static_cast<std::size_t>(n), -1);
    std::vector<const char *> names(static_cast<std::size_t>(n), nullptr);
    EXPECT_EQ(BIYOS_getoptval(env.get(), opt, n, numbers.data(), names.data()), BIYOS_OK);
    Values found;
    for (std::size_t k = 0; k < numbers.size(); ++k)
    {
        found.emplace_back(numbers[k], names[k] == nullptr ? "(null)" : names[k]);
    }
    return found;
}

Values parts_of(const Env &env, BIYOS_int opt)
{
    BIYOS_index n = -1;
    EXPECT_EQ(BIYOS_getnoptval(env.get(), opt, &n), BIYOS_OK);
    std::vector<BIYOS_mask> bits(static_cast<std::size_t>(n), 0);
    std::vector<const char *> names(static_cast<std::size_t>(n), nullptr);
    EXPECT_EQ(BIYOS_getoptflg(env.get(), opt, n, bits.data(), names.data()), BIYOS_OK);
    Values found;
    for (std::size_t k = 0; k < bits.size(); ++k)
    {
        EXPECT_EQ(bits[k], BIYOS_mask{1} << k) << opt;
        found.emplace_back(static_cast<BIYOS_int>(k), names[k] == nullptr ? "(null)" : names[k]);
    }
    return found;
}

void expect_refused(const Env &env, BIYOS_int opt)
{
    BIYOS_index n = -1;
    BIYOS_int number = -1;
    BIYOS_mask bit = 0;
    EXPECT_EQ(BIYOS_getnoptval(env.get(), opt, &n), BIYOS_ERR_BADARG) << opt;
    EXPECT_EQ(BIYOS_getoptval(env.get(), opt, 1, &number, nullptr), BIYOS_ERR_BADARG) << opt;
    EXPECT_EQ(BIYOS_getoptflg(env.get(), opt, 1, &bit, nullptr), BIYOS_ERR_BADARG) << opt;
}

void expect_choices(const Env &env, BIYOS_int opt)
{
    BIYOS_int kind = 0;
    BIYOS_int number = -1;
    BIYOS_mask bit = 0;
    ASSERT_EQ(BIYOS_getoptknd(env.get(), opt, &kind), BIYOS_OK);
    switch (static_cast<OptionKind>(kind))
    {
    case OptionKind::Bool:
    case OptionKind::Int:
    case OptionKind::Double:
    case OptionKind::String:
        expect_refused(env, opt);
        break;
    case OptionKind::Enum:
        EXPECT_FALSE(values_of(env, opt).empty()) << opt;
        EXPECT_EQ(BIYOS_getoptflg(env.get(), opt, 64, &bit, nullptr), BIYOS_ERR_BADARG) << opt;
        break;
    case OptionKind::Flags:
        EXPECT_FALSE(parts_of(env, opt).empty()) << opt;
        EXPECT_EQ(BIYOS_getoptval(env.get(), opt, 64, &number, nullptr), BIYOS_ERR_BADARG) << opt;
        break;
    }
}

}

TEST(CApiTest, OptionChoices)
{
    const Env env;
    BIYOS_int n = 0;
    ASSERT_EQ(BIYOS_getnopt(env.get(), &n), BIYOS_OK);
    for (BIYOS_int opt = 1; opt <= n; ++opt)
    {
        expect_choices(env, opt);
    }
}

TEST(CApiTest, OptionValues)
{
    const Env env;
    const Values checking{{BIYOS_CHK_NONE, "none"},
                          {BIYOS_CHK_CHEAP, "cheap"},
                          {BIYOS_CHK_FULL, "full"}};
    const Values fd{{BIYOS_FD_FORWARD, "forward"}, {BIYOS_FD_CENTRAL, "central"}};
    const Values stopping{{BIYOS_STOP_AUTO, "auto"},
                          {BIYOS_STOP_KKT, "kkt"},
                          {BIYOS_STOP_GAP, "gap"}};
    EXPECT_EQ(values_of(env, BIYOS_OPT_CHK), checking);
    EXPECT_EQ(values_of(env, BIYOS_OPT_FD), fd);
    EXPECT_EQ(values_of(env, BIYOS_OPT_STOPPING), stopping);
}

TEST(CApiTest, ValueParts)
{
    const Env env;
    std::array<BIYOS_int, 3> numbers{};
    std::array<const char *, 3> names{};
    EXPECT_EQ(BIYOS_getoptval(env.get(), BIYOS_OPT_CHK, 3, numbers.data(), nullptr), BIYOS_OK);
    EXPECT_EQ(numbers, (std::array<BIYOS_int, 3>{BIYOS_CHK_NONE, BIYOS_CHK_CHEAP, BIYOS_CHK_FULL}));
    EXPECT_EQ(BIYOS_getoptval(env.get(), BIYOS_OPT_CHK, 4, nullptr, names.data()), BIYOS_OK);
    EXPECT_EQ(std::string_view(names[2]), "full");
}

TEST(CApiTest, ValueKinds)
{
    const Env env;
    BIYOS_index n = -1;
    BIYOS_int number = -1;
    BIYOS_mask bit = 7;
    const char *name = nullptr;
    EXPECT_EQ(BIYOS_getnoptval(env.get(), BIYOS_OPT_MAXTIME, &n), BIYOS_ERR_BADARG);
    EXPECT_EQ(env.message(), std::string(kOption) + "'maxtime': is a double, not an enum or flags");
    EXPECT_EQ(BIYOS_getoptval(env.get(), BIYOS_OPT_SEED, 1, &number, &name), BIYOS_ERR_BADARG);
    EXPECT_EQ(env.message(), std::string(kOption) + "'seed': is an int, not an enum");
    EXPECT_EQ(BIYOS_getoptflg(env.get(), BIYOS_OPT_CHK, 3, &bit, &name), BIYOS_ERR_BADARG);
    EXPECT_EQ(env.message(), std::string(kOption) + "'checking': is an enum, not flags");
    EXPECT_EQ(n, -1);
    EXPECT_EQ(number, -1);
    EXPECT_EQ(bit, 7U);
    EXPECT_EQ(name, nullptr);
}

TEST(CApiTest, ValueCap)
{
    const Env env;
    std::array<BIYOS_int, 3> numbers{-1, -1, -1};
    std::array<const char *, 3> names{};
    EXPECT_EQ(BIYOS_getoptval(env.get(), BIYOS_OPT_CHK, 2, numbers.data(), names.data()),
              BIYOS_ERR_BADARG);
    EXPECT_EQ(env.message(), std::string(kArgument) + "'cap': holds 2 of the 3 values");
    EXPECT_EQ(BIYOS_getoptval(env.get(), BIYOS_OPT_CHK, -1, numbers.data(), names.data()),
              BIYOS_ERR_BADARG);
    EXPECT_EQ(env.message(), std::string(kArgument) + "'cap': -1 is negative");
    EXPECT_EQ(numbers, (std::array<BIYOS_int, 3>{-1, -1, -1}));
    EXPECT_EQ(names, (std::array<const char *, 3>{}));
}

TEST(CApiTest, ValueIds)
{
    const Env env;
    BIYOS_int n = 0;
    ASSERT_EQ(BIYOS_getnopt(env.get(), &n), BIYOS_OK);
    for (const BIYOS_int opt : {0, n + 1})
    {
        const std::string message = std::string(kOption) + std::to_string(opt) + ": unknown";
        BIYOS_index count = -1;
        BIYOS_int number = -1;
        BIYOS_mask bit = 7;
        const char *name = nullptr;
        EXPECT_EQ(BIYOS_getnoptval(env.get(), opt, &count), BIYOS_ERR_BADARG);
        EXPECT_EQ(env.message(), message);
        EXPECT_EQ(BIYOS_getoptval(env.get(), opt, 1, &number, &name), BIYOS_ERR_BADARG);
        EXPECT_EQ(env.message(), message);
        EXPECT_EQ(BIYOS_getoptflg(env.get(), opt, 1, &bit, &name), BIYOS_ERR_BADARG);
        EXPECT_EQ(env.message(), message);
        EXPECT_EQ(bit, 7U);
        EXPECT_EQ(count, -1);
        EXPECT_EQ(number, -1);
        EXPECT_EQ(name, nullptr);
    }
}

TEST(CApiTest, ValueNulls)
{
    const Env env;
    BIYOS_index n = -1;
    BIYOS_int number = -1;
    BIYOS_mask bit = 7;
    EXPECT_EQ(BIYOS_getnoptval(env.get(), BIYOS_OPT_CHK, nullptr), BIYOS_ERR_BADARG);
    EXPECT_EQ(env.message(), std::string(kArgument) + "'n': is null");
    EXPECT_EQ(BIYOS_getnoptval(nullptr, BIYOS_OPT_CHK, &n), BIYOS_ERR_BADARG);
    EXPECT_EQ(BIYOS_getoptval(nullptr, BIYOS_OPT_CHK, 1, &number, nullptr), BIYOS_ERR_BADARG);
    EXPECT_EQ(BIYOS_getoptflg(nullptr, BIYOS_OPT_CHK, 1, &bit, nullptr), BIYOS_ERR_BADARG);
    EXPECT_EQ(bit, 7U);
    EXPECT_EQ(n, -1);
    EXPECT_EQ(number, -1);
}
