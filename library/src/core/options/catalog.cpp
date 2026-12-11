#include "core/options/options.hpp"

#include "core/env/error.hpp"
#include "core/options/choices.hpp"
#include "core/options/table.hpp"
#include "core/options/text.hpp"
#include "core/options/value.hpp"
#include "core/text/text.hpp"

#include <algorithm>
#include <cstddef>
#include <optional>
#include <span>
#include <string_view>
#include <variant>

namespace biyos
{

namespace
{

constexpr OptionKind kind_of(const BoolRule &)
{
    return OptionKind::Bool;
}

constexpr OptionKind kind_of(const IntRule &)
{
    return OptionKind::Int;
}

constexpr OptionKind kind_of(const DoubleRule &)
{
    return OptionKind::Double;
}

constexpr OptionKind kind_of(const StringRule &)
{
    return OptionKind::String;
}

constexpr OptionKind kind_of(const EnumRule &)
{
    return OptionKind::Enum;
}

constexpr OptionKind kind_of(const FlagsRule &)
{
    return OptionKind::Flags;
}

}

int n_options()
{
    return static_cast<int>(option_table().size());
}

Option find_option(std::string_view name)
{
    const std::span<const OptionSpec> table = option_table();
    const auto spec = std::ranges::find(table, name, &OptionSpec::name);
    if (spec == table.end())
    {
        throw Error(ErrorKind::InvalidArgument, subject(name), "unknown");
    }
    return spec->id;
}

Option find_option(int id)
{
    if (id < 1 || static_cast<std::size_t>(id) > option_table().size())
    {
        throw Error(ErrorKind::InvalidArgument, "option " + text_of(id), "unknown");
    }
    return static_cast<Option>(id);
}

std::string_view name_of(Option option)
{
    return row_of(option_table(), option).name;
}

std::string_view doc_of(Option option)
{
    return row_of(option_table(), option).doc;
}

Scope scope_of(Option option)
{
    return row_of(option_table(), option).scope;
}

OptionKind kind_of(Option option)
{
    const OptionSpec &spec = row_of(option_table(), option);
    return std::visit([](const auto &rule) { return kind_of(rule); }, spec.rule);
}

Versions versions_of(Option option)
{
    return row_of(option_table(), option).versions;
}

std::optional<Option> replacement_of(Option option)
{
    return row_of(option_table(), option).replacement;
}

bool bool_default(Option option)
{
    const OptionSpec &spec = row_of(option_table(), option);
    return bool_of(spec, default_of(spec));
}

int int_default(Option option)
{
    const OptionSpec &spec = row_of(option_table(), option);
    return int_of(spec, default_of(spec));
}

Real double_default(Option option)
{
    const OptionSpec &spec = row_of(option_table(), option);
    return double_of(spec, default_of(spec));
}

std::string_view string_default(Option option)
{
    const OptionSpec &spec = row_of(option_table(), option);
    return string_of(spec, default_of(spec));
}

const IntRule &int_rule(Option option)
{
    return rule_of<IntRule>(row_of(option_table(), option));
}

const DoubleRule &double_rule(Option option)
{
    return rule_of<DoubleRule>(row_of(option_table(), option));
}

const EnumRule &enum_rule(Option option)
{
    return rule_of<EnumRule>(row_of(option_table(), option));
}

std::size_t n_choices(Option option)
{
    return n_choices(row_of(option_table(), option));
}

std::span<const FlagPart> parts_of(Option option)
{
    return parts_of(row_of(option_table(), option));
}

Masks part_defaults(Option option)
{
    return part_defaults(row_of(option_table(), option));
}

}
