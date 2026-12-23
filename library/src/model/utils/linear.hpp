#pragma once

#include "model/model.hpp"

#include <vector>

namespace biyos
{

std::vector<bool> covered_functions(const Model &model);
std::vector<bool> quadratic_functions(const Model &model);
std::vector<bool> affine_functions(const Model &model);
bool linear(const Model &model);

}
