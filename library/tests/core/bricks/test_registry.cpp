#include "failure.hpp"
#include "tally.hpp"

#include "core/bricks/brick.hpp"
#include "core/bricks/registry.hpp"
#include "core/env/env.hpp"
#include "core/options/lookup.hpp"
#include "core/options/options.hpp"
#include "core/timing/clock.hpp"

#include <gtest/gtest.h>

#include <array>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace
{

using biyos::Brick;
using biyos::Env;
using biyos::Lookup;
using biyos::Option;
using biyos::role;
using biyos::selectable;
using biyos::SystemClock;
using biyos::test::failure;
using biyos::test::kScanOptions;
using biyos::test::kTallyChoice;
using biyos::test::kTallyFloor;
using biyos::test::kTallySpecs;
using biyos::test::Scan;
using biyos::test::Sorted;
using biyos::test::Tally;
using biyos::test::tally_env;

class Preset : public Brick
{
  public:
    static constexpr std::string_view kRole = "preset";
};

std::unique_ptr<Tally> nothing(const Lookup &)
{
    return nullptr;
}

std::unique_ptr<Tally> scan(const Lookup &)
{
    return std::make_unique<Scan>(0);
}

struct Floored
{
    int floor;

    std::unique_ptr<Tally> operator()(const Lookup &) const
    {
        return std::make_unique<Scan>(floor);
    }
};

}

TEST(RegistryTest, Names)
{
    const auto env = tally_env();
    EXPECT_EQ(env->registry().names<Tally>(), (std::vector<std::string>{"scan", "sorted"}));
}

TEST(RegistryTest, Selectable)
{
    EXPECT_TRUE(selectable<Tally>);
    EXPECT_TRUE(role<Preset>);
    EXPECT_FALSE(selectable<Preset>);
}

TEST(RegistryTest, Options)
{
    const auto env = tally_env();
    const auto options = env->registry().options<Tally>("scan");
    EXPECT_EQ(std::vector<Option>(options.begin(), options.end()),
              std::vector<Option>{kTallyFloor});
    EXPECT_TRUE(env->registry().options<Tally>("sorted").empty());
}

TEST(RegistryTest, Select)
{
    const auto env = tally_env();
    EXPECT_NE(dynamic_cast<Scan *>(env->registry().select<Tally>(Lookup(env->options())).get()),
              nullptr);
    env->options().set_string(kTallyChoice, "sorted");
    EXPECT_NE(dynamic_cast<Sorted *>(env->registry().select<Tally>(Lookup(env->options())).get()),
              nullptr);
}

TEST(RegistryTest, OwnOptions)
{
    const auto env = tally_env();
    env->options().set_int(kTallyFloor, 2);
    const auto brick = env->registry().make<Tally>("scan", Lookup(env->options()));
    const std::array values{1, 2, 3, 4};
    EXPECT_EQ(brick->count(values), 2U);
}

TEST(RegistryTest, Fresh)
{
    const auto env = tally_env();
    const Lookup lookup(env->options());
    const auto first = env->registry().make<Tally>("sorted", lookup);
    const auto second = env->registry().make<Tally>("sorted", lookup);
    EXPECT_NE(first.get(), second.get());
}

TEST(RegistryTest, Unknown)
{
    const auto env = tally_env();
    env->options().set_string(kTallyChoice, "heap");
    const Lookup lookup(env->options());
    EXPECT_EQ(failure([&] { env->registry().select<Tally>(lookup); }),
              "invalid argument: option 'tally': 'heap' is not one of scan, sorted");
}

TEST(RegistryTest, Duplicate)
{
    const auto env = tally_env();
    EXPECT_EQ(failure([&] { env->registry().add<Tally>("scan", {}, scan); }),
              "invalid argument: tally brick 'scan': is already registered");
}

TEST(RegistryTest, EmptyName)
{
    const auto env = tally_env();
    EXPECT_EQ(failure([&] { env->registry().add<Tally>("", {}, scan); }),
              "invalid argument: brick name: is empty");
}

TEST(RegistryTest, SharedOption)
{
    const auto env = tally_env();
    EXPECT_EQ(failure([&] { env->registry().add<Tally>("copy", kScanOptions, scan); }),
              "internal error: option 2: belongs to tally brick 'scan'");
}

TEST(RegistryTest, MissingOption)
{
    const auto env = tally_env();
    const std::array options{Option{7}};
    EXPECT_EQ(failure([&] { env->registry().add<Tally>("copy", options, scan); }),
              "internal error: option 7: has no table row");
}

TEST(RegistryTest, Remove)
{
    const auto env = tally_env();
    env->registry().add_user<Tally>("user", scan);
    env->registry().remove<Tally>("user");
    EXPECT_EQ(env->registry().names<Tally>(), (std::vector<std::string>{"scan", "sorted"}));
    EXPECT_EQ(failure([&] { env->registry().remove<Tally>("user"); }),
              "invalid argument: tally brick 'user': is not registered");
}

TEST(RegistryTest, Native)
{
    const auto env = tally_env();
    EXPECT_EQ(failure([&] { env->registry().remove<Tally>("sorted"); }),
              "invalid argument: tally brick 'sorted': is native, not removable");
    EXPECT_EQ(env->registry().names<Tally>(), (std::vector<std::string>{"scan", "sorted"}));
}

TEST(RegistryTest, Factory)
{
    const auto env = tally_env();
    env->registry().add_user<Tally>("user", Floored{.floor = 7});
    const Floored *factory = env->registry().factory_of<Tally, Floored>("user");
    ASSERT_NE(factory, nullptr);
    EXPECT_EQ(factory->floor, 7);
    EXPECT_EQ((env->registry().factory_of<Tally, Floored>("scan")), nullptr);
    EXPECT_EQ(failure([&] { env->registry().factory_of<Tally, Floored>("heap"); }),
              "invalid argument: tally brick 'heap': is not registered");
}

TEST(RegistryTest, UserDuplicate)
{
    const auto env = tally_env();
    EXPECT_EQ(failure([&] { env->registry().add_user<Tally>("scan", scan); }),
              "invalid argument: tally brick 'scan': is already registered");
}

TEST(RegistryTest, Null)
{
    const auto env = tally_env();
    env->registry().add<Tally>("empty", {}, nothing);
    const Lookup lookup(env->options());
    EXPECT_EQ(failure([&] { env->registry().make<Tally>("empty", lookup); }),
              "internal error: tally brick 'empty': was not made");
}

TEST(RegistryTest, Separate)
{
    const auto env = tally_env();
    const Env other(std::make_unique<SystemClock>(), kTallySpecs);
    EXPECT_TRUE(other.registry().names<Tally>().empty());
    EXPECT_EQ(env->registry().names<Tally>().size(), 2U);
}
