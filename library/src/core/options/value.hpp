#pragma once

#include "core/env/error.hpp"
#include "core/events/stream.hpp"
#include "core/numbers.hpp"
#include "core/options/options.hpp"
#include "core/options/text.hpp"
#include "core/text/strings.hpp"

#include <cstddef>
#include <span>
#include <string>
#include <string_view>
#include <variant>

namespace biyos
{

template <typename Rule> const Rule &rule_of(const OptionSpec &spec)
{
    if (const Rule *rule = std::get_if<Rule>(&spec.rule))
    {
        return *rule;
    }
    const std::string held(noun(spec));
    const std::string wanted(noun(Rule{}));
    throw Error(ErrorKind::InvalidArgument, subject(spec.name), "is " + held + ", not " + wanted);
}

const OptionSpec &checked_row(std::span<const OptionSpec> table,
                              Option option,
                              const OptionValue &value);

std::string retired_notice(std::span<const OptionSpec> table, const OptionSpec &spec);

void warn_deprecated(Stream stream,
                     std::span<const OptionSpec> table,
                     const OptionSpec &spec) noexcept;

void warn_capped(Stream stream,
                 const OptionSpec &spec,
                 const OptionValue &value,
                 std::size_t limit) noexcept;

OptionValue kept(Strings &strings, const OptionValue &value);
OptionValue default_of(const OptionSpec &spec);

bool bool_of(const OptionSpec &spec, const OptionValue &value);
int int_of(const OptionSpec &spec, const OptionValue &value);
Real double_of(const OptionSpec &spec, const OptionValue &value);
std::string_view string_of(const OptionSpec &spec, const OptionValue &value);
int enum_of(const OptionSpec &spec, const OptionValue &value);
Masks flags_of(const OptionSpec &spec, const OptionValue &value);
PartState state_of(const OptionSpec &spec, const OptionValue &value, Mask part);

}
