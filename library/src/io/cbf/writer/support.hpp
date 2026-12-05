#pragma once

#include "model/model.hpp"

#include <string_view>

namespace biyos::cbf
{

inline constexpr std::string_view kFormat = "CBF";

void check_support(const Model &model);

}
