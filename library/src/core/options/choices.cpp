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

Masks with_default(Masks masks, const FlagPart &part)
{
    switch (part.default_value)
    {
    case PartDefault::On:
        masks.on |= part.bit;
        break;
    case PartDefault::Off:
        masks.off |= part.bit;
        break;
    case PartDefault::Automatic:
        break;
    }
    return masks;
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

Masks part_defaults(const OptionSpec &spec)
{
    Masks masks;
    for (const FlagPart &part : rule_of<FlagsRule>(spec).parts)
    {
        masks = with_default(masks, part);
    }
    return masks;
}

}
