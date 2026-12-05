#pragma once

#include "core/numbers.hpp"
#include "model/model.hpp"

#include <span>

namespace biyos::solver::nlp
{

void check_model(const Model &model);
void check_start(const Model &model, std::span<const Real> start);

}
