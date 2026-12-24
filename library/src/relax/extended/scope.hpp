#pragma once

#include "core/env/error.hpp"
#include "core/numbers.hpp"
#include "model/model.hpp"

#include <optional>
#include <vector>

namespace biyos::relax
{

std::vector<Index> used_functions(const Model &model);
std::optional<Error> refusal(const Model &model);

}
