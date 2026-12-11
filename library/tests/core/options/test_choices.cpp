#include "core/env/error.hpp"
#include "core/env/version.hpp"
#include "core/options/choices.hpp"
#include "core/options/options.hpp"

#include <gtest/gtest.h>

#include <array>
#include <cstddef>
#include <functional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace
{

using biyos::EnumRule;
using biyos::EnumValue;
using biyos::Error;
using biyos::FlagPart;
using biyos::FlagsRule;
using biyos::IntRule;
using biyos::Mask;
using biyos::Masks;
using biyos::n_choices;
using biyos::Option;
using biyos::OptionSpec;
using biyos::part_defaults;
using biyos::PartDefault;
using biyos::parts_of;
using biyos::Scope;
using biyos::Version;

using Listed = std::vector<std::pair<Mask, std::string_view>>;

constexpr Version kFirst{0, 0, 1};

constexpr std::array kLevels{
    EnumValue{.number = 1, .name = "low"},
    EnumValue{.number = 2, .name = "high"},
};

constexpr std::array kParts{
    FlagPart{
        .bit = Mask{1} << 0,
        .name = "dual",
        .default_value = PartDefault::On,
    },
    FlagPart{
        .bit = Mask{1} << 1,
        .name = "probe",
        .default_value = PartDefault::Off,
    },
    FlagPart{
        .bit = Mask{1} << 2,
        .name = "scale",
        .default_value = PartDefault::Automatic,
    },
};

constexpr OptionSpec spec_of(const auto &rule)
{
    return OptionSpec{
        .id = Option{1},
        .name = "choice",
        .scope = Scope::Model,
        .rule = rule,
        .doc = "Choice.",
        .versions = {.since = kFirst},
    };
}

Listed listed(const OptionSpec &spec)
{
    Listed found;
    for (const FlagPart &part : parts_of(spec))
    {
        found.emplace_back(part.bit, part.name);
    }
    return found;
}

std::string failure(const std::function<void()> &body)
{
    try
    {
        body();
    }
    catch (const Error &error)
    {
        return error.what();
    }
    return "no error";
}

struct Wide
{
    explicit Wide(std::size_t count)
    {
        for (std::size_t i = 0; i < count; ++i)
        {
            names.push_back("p" + std::to_string(i));
        }
        for (std::size_t i = 0; i < count; ++i)
        {
            parts.push_back(FlagPart{
                .bit = Mask{1} << i,
                .name = names[i],
                .default_value = PartDefault::Automatic,
            });
        }
    }
    Wide(const Wide &) = delete;
    Wide &operator=(const Wide &) = delete;

    std::vector<std::string> names;
    std::vector<FlagPart> parts;
};

}

TEST(ChoiceTest, EnumCount)
{
    const OptionSpec spec = spec_of(EnumRule{.default_value = 1, .values = kLevels});
    EXPECT_EQ(n_choices(spec), 2U);
}

TEST(ChoiceTest, FlagCount)
{
    const OptionSpec spec = spec_of(FlagsRule{.parts = kParts});
    EXPECT_EQ(n_choices(spec), 3U);
}

TEST(ChoiceTest, FlagParts)
{
    const OptionSpec spec = spec_of(FlagsRule{.parts = kParts});
    EXPECT_EQ(listed(spec), (Listed{{1, "dual"}, {2, "probe"}, {4, "scale"}}));
}

TEST(ChoiceTest, WidestPart)
{
    const Wide all(64);
    const OptionSpec spec = spec_of(FlagsRule{.parts = all.parts});
    const Listed found = listed(spec);
    ASSERT_EQ(n_choices(spec), 64U);
    ASSERT_EQ(found.size(), 64U);
    EXPECT_EQ(found.back().first, Mask{1} << 63);
    EXPECT_EQ(found.back().second, "p63");
}

TEST(ChoiceTest, OtherKinds)
{
    const OptionSpec spec = spec_of(IntRule{.default_value = 0});
    EXPECT_EQ(failure([&spec] { n_choices(spec); }),
              "invalid argument: option 'choice': is an int, not an enum or flags");
}

TEST(ChoiceTest, PartsOfOthers)
{
    const OptionSpec spec = spec_of(EnumRule{.default_value = 1, .values = kLevels});
    EXPECT_EQ(failure([&spec] { parts_of(spec); }),
              "invalid argument: option 'choice': is an enum, not flags");
}

TEST(ChoiceTest, PartDefaults)
{
    const OptionSpec spec = spec_of(FlagsRule{.parts = kParts});
    EXPECT_EQ(part_defaults(spec), (Masks{.on = 1, .off = 2}));
}

TEST(ChoiceTest, DefaultsOfOthers)
{
    const OptionSpec spec = spec_of(EnumRule{.default_value = 1, .values = kLevels});
    EXPECT_EQ(failure([&spec] { part_defaults(spec); }),
              "invalid argument: option 'choice': is an enum, not flags");
}
