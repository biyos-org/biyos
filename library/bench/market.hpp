#pragma once

#include "linalg/sparse/matrix.hpp"

#include <istream>
#include <string>

namespace biyos::bench
{

linalg::Matrix read_market(std::istream &input, const std::string &file);

}
