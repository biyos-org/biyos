#pragma once

#include "core/options/options.hpp"

#include <cstddef>
#include <span>

namespace biyos
{

std::size_t n_choices(const OptionSpec &spec);
std::span<const FlagPart> parts_of(const OptionSpec &spec);
Masks part_defaults(const OptionSpec &spec);

}
