#include "core/options/value.hpp"

#include "core/env/error.hpp"
#include "core/env/version.hpp"
#include "core/numbers.hpp"
#include "core/options/table.hpp"
#include "core/options/text.hpp"
#include "core/text/text.hpp"

#include <algorithm>
#include <cstddef>
#include <span>
#include <string>
#include <string_view>
#include <variant>

namespace biyos
{

namespace
{

template <typename Rule, typename T>
void check_range(const OptionSpec &spec, const Rule &rule, T value)
{
    if (rule.lower <= value && value <= rule.upper)
    {
        return;
    }
    const std::string range = interval_of(rule.lower, rule.upper);
    throw Error(ErrorKind::InvalidArgument,
                subject(spec.name),
                text_of(value) + " is outside " + range);
}

void check_value(const OptionSpec &spec, const EnumRule &rule, int value)
{
    if (std::ranges::find(rule.values, value, &EnumValue::number) != rule.values.end())
    {
        return;
    }
    throw Error(ErrorKind::InvalidArgument,
                subject(spec.name),
                text_of(value) + " is not one of " + joined(rule.values));
}

void check_value(const OptionSpec &spec, const FlagsRule &rule, const Masks &value)
{
    Mask listed = 0;
    for (const FlagPart &part : rule.parts)
    {
        listed |= part.bit;
    }
    if (const Mask outside = (value.on | value.off) & ~listed; outside != 0)
    {
        const std::string reason = "sets " + bits(outside) + " outside its parts ";
        throw Error(ErrorKind::InvalidArgument, subject(spec.name), reason + joined(rule.parts));
    }
    if (const Mask both = value.on & value.off; both != 0)
    {
        const std::string reason = "sets " + bits(both) + " both on and off";
        throw Error(ErrorKind::InvalidArgument, subject(spec.name), reason);
    }
}

bool default_of(const BoolRule &rule)
{
    return rule.default_value;
}

int default_of(const IntRule &rule)
{
    return rule.default_value;
}

Real default_of(const DoubleRule &rule)
{
    return rule.default_value;
}

std::string_view default_of(const StringRule &rule)
{
    return rule.default_value;
}

int default_of(const EnumRule &rule)
{
    return rule.default_value;
}

Masks default_of(const FlagsRule &)
{
    return Masks{};
}

const OptionSpec &settable(std::span<const OptionSpec> table, Option option)
{
    const OptionSpec &spec = row_of(table, option);
    if (!spec.versions.retired)
    {
        return spec;
    }
    throw Error(ErrorKind::InvalidArgument, subject(spec.name), retired_notice(table, spec));
}

void admit(const OptionSpec &spec, bool)
{
    rule_of<BoolRule>(spec);
}

void admit(const OptionSpec &spec, int value)
{
    if (const EnumRule *rule = std::get_if<EnumRule>(&spec.rule))
    {
        check_value(spec, *rule, value);
    }
    else
    {
        check_range(spec, rule_of<IntRule>(spec), value);
    }
}

void admit(const OptionSpec &spec, Real value)
{
    check_range(spec, rule_of<DoubleRule>(spec), value);
}

void admit(const OptionSpec &spec, std::string_view)
{
    rule_of<StringRule>(spec);
}

void admit(const OptionSpec &spec, const Masks &value)
{
    check_value(spec, rule_of<FlagsRule>(spec), value);
}

void describe(Event &event, std::span<const OptionSpec> table, const OptionSpec &spec)
{
    const Version deprecated = *spec.versions.deprecated;
    const std::string_view replacement = row_of(table, *spec.replacement).name;
    event.module = "core";
    event.text = subject(spec.name) + ": " + notice("deprecated", deprecated, replacement);
    event.fields.push_back(Field{.name = "option", .value = std::string(spec.name)});
    event.fields.push_back(Field{.name = "deprecated", .value = dotted(deprecated)});
    event.fields.push_back(Field{.name = "replacement", .value = std::string(replacement)});
}

void describe(Event &event, const OptionSpec &spec, int threads, std::size_t limit)
{
    const std::string hardware = text_of(limit);
    event.module = "core";
    event.text = subject(spec.name) + ": " + text_of(threads) + " is above the " + hardware +
                 " hardware threads, so " + hardware + " run";
    event.fields.push_back(Field{.name = "option", .value = std::string(spec.name)});
    event.fields.push_back(Field{.name = "value", .value = text_of(threads)});
    event.fields.push_back(Field{.name = "hardware", .value = hardware});
}

}

const OptionSpec &checked_row(std::span<const OptionSpec> table,
                              Option option,
                              const OptionValue &value)
{
    const OptionSpec &spec = settable(table, option);
    std::visit([&spec](const auto &held) { admit(spec, held); }, value);
    return spec;
}

std::string retired_notice(std::span<const OptionSpec> table, const OptionSpec &spec)
{
    const std::string_view replacement = row_of(table, *spec.replacement).name;
    return notice("retired", *spec.versions.retired, replacement);
}

void warn_deprecated(Stream stream,
                     std::span<const OptionSpec> table,
                     const OptionSpec &spec) noexcept
{
    if (!spec.versions.deprecated)
    {
        return;
    }
    const auto fill = [&](Event &event) { describe(event, table, spec); };
    stream.emit(EventKind::Message, EventLevel::Warning, fill);
}

void warn_capped(Stream stream,
                 const OptionSpec &spec,
                 const OptionValue &value,
                 std::size_t limit) noexcept
{
    const int *threads = std::get_if<int>(&value);
    if (spec.id != Option::Threads || threads == nullptr || to_size(*threads) <= limit)
    {
        return;
    }
    const auto fill = [&](Event &event) { describe(event, spec, *threads, limit); };
    stream.emit(EventKind::Message, EventLevel::Warning, fill);
}

OptionValue kept(Strings &strings, const OptionValue &value)
{
    if (const std::string_view *text = std::get_if<std::string_view>(&value))
    {
        return strings.keep(*text);
    }
    return value;
}

OptionValue default_of(const OptionSpec &spec)
{
    const auto value_of = [](const auto &rule) { return OptionValue(default_of(rule)); };
    return std::visit(value_of, spec.rule);
}

bool bool_of(const OptionSpec &spec, const OptionValue &value)
{
    rule_of<BoolRule>(spec);
    return std::get<bool>(value);
}

int int_of(const OptionSpec &spec, const OptionValue &value)
{
    if (!std::holds_alternative<EnumRule>(spec.rule))
    {
        rule_of<IntRule>(spec);
    }
    return std::get<int>(value);
}

Real double_of(const OptionSpec &spec, const OptionValue &value)
{
    rule_of<DoubleRule>(spec);
    return std::get<Real>(value);
}

std::string_view string_of(const OptionSpec &spec, const OptionValue &value)
{
    rule_of<StringRule>(spec);
    return std::get<std::string_view>(value);
}

int enum_of(const OptionSpec &spec, const OptionValue &value)
{
    rule_of<EnumRule>(spec);
    return std::get<int>(value);
}

Masks flags_of(const OptionSpec &spec, const OptionValue &value)
{
    rule_of<FlagsRule>(spec);
    return std::get<Masks>(value);
}

PartState state_of(const OptionSpec &spec, const OptionValue &value, Mask part)
{
    const FlagsRule &rule = rule_of<FlagsRule>(spec);
    if (std::ranges::find(rule.parts, part, &FlagPart::bit) == rule.parts.end())
    {
        throw Error(ErrorKind::Internal, subject(spec.name), "has no part " + text_of(part));
    }
    const Masks &masks = std::get<Masks>(value);
    if ((masks.on & part) != 0)
    {
        return PartState::On;
    }
    if ((masks.off & part) != 0)
    {
        return PartState::Off;
    }
    return PartState::Default;
}

}
