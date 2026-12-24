#pragma once

#include "core/timing/timer.hpp"

#include <cstddef>
#include <string_view>

namespace biyos::test
{

bool under(const TimingTree &tree, std::size_t at, std::string_view name);

}
