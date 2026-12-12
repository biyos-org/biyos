#pragma once

#include "linalg/matrix.hpp"

#include <span>

namespace bench
{

double backward_of(const Matrix &matrix, std::span<const double> b, std::span<const double> x);

}
