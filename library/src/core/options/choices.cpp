#include "core/options/choices.hpp"

#include "core/env/error.hpp"
#include "core/options/text.hpp"
#include "core/options/value.hpp"

#include <cstddef>
#include <span>
#include <string>
#include <variant>

namespace biyos
{

namespace
{

std::size_t counted(const OptionSpec &, const EnumRule &rule)
{
    return rule.values.size();
}

std::size_t counted(const OptionSpec &, const FlagsRule &rule)
{
    return rule.parts.size();
}

template <typename Rule> std::size_t counted(const OptionSpec &spec, const Rule &rule)
{
    const std::string held(noun(rule));
    throw Error(ErrorKind::InvalidArgument,
                subject(spec.name),
                "is " + held + ", not an enum or flags");
}

}

std::size_t n_choices(const OptionSpec &spec)
{
    return std::visit([&spec](const auto &rule) { return counted(spec, rule); }, spec.rule);
}

std::span<const FlagPart> parts_of(const OptionSpec &spec)
{
    return rule_of<FlagsRule>(spec).parts;
}

}
