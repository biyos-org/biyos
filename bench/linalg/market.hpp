#pragma once

#include "linalg/matrix.hpp"

#include <istream>
#include <string>

namespace bench
{

Matrix read_market(std::istream &input, const std::string &file);

}
