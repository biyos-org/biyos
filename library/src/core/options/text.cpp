#include "core/options/text.hpp"

#include "core/text/text.hpp"

#include <bit>
#include <span>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

namespace biyos
{

namespace
{

std::string numbered(int number, std::string_view name)
{
    return text_of(number) + " (" + std::string(name) + ")";
}

}

std::string subject(std::string_view name)
{
    return "option '" + std::string(name) + "'";
}

std::string joined(std::span<const EnumValue> values)
{
    std::vector<std::string> names;
    for (const EnumValue &value : values)
    {
        names.push_back(numbered(value.number, value.name));
    }
    return joined(names);
}

std::string joined(std::span<const FlagPart> parts)
{
    std::vector<std::string> names;
    for (const FlagPart &part : parts)
    {
        names.push_back(numbered(std::countr_zero(part.bit), part.name));
    }
    return joined(names);
}

std::string joined(std::span<const std::string> names)
{
    std::string text;
    for (const std::string &name : names)
    {
        if (!text.empty())
        {
            text += ", ";
        }
        text += name;
    }
    return text;
}

std::string bits(Mask mask)
{
    std::vector<std::string> numbers;
    for (Mask rest = mask; rest != 0; rest &= rest - 1)
    {
        numbers.push_back(text_of(std::countr_zero(rest)));
    }
    return (std::has_single_bit(mask) ? "bit " : "bits ") + joined(numbers);
}

std::string_view noun(const BoolRule &)
{
    return "a bool";
}

std::string_view noun(const IntRule &)
{
    return "an int";
}

std::string_view noun(const DoubleRule &)
{
    return "a double";
}

std::string_view noun(const StringRule &)
{
    return "a string";
}

std::string_view noun(const EnumRule &)
{
    return "an enum";
}

std::string_view noun(const FlagsRule &)
{
    return "flags";
}

std::string_view noun(const OptionSpec &spec)
{
    return std::visit([](const auto &rule) { return noun(rule); }, spec.rule);
}

std::string dotted(Version version)
{
    return text_of(version.major) + "." + text_of(version.minor) + "." + text_of(version.patch);
}

std::string notice(std::string_view stage, Version version, std::string_view replacement)
{
    const std::string use = ", use '" + std::string(replacement) + "'";
    return std::string(stage) + " in " + dotted(version) + use;
}

}
