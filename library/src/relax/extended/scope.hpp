#pragma once

#include "core/env/error.hpp"
#include "core/numbers.hpp"
#include "expr/graph/graph.hpp"
#include "model/model.hpp"

#include <optional>
#include <vector>

namespace biyos::relax
{

bool is_identity(const Graph &graph, Offset node);
std::vector<Index> used_functions(const Model &model);
std::optional<Error> refusal(const Model &model);

}
