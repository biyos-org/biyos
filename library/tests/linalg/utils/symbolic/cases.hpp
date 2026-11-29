#pragma once

#include "core/numbers.hpp"
#include "linalg/sparse/pattern.hpp"
#include "linalg/sparse/permutation.hpp"

#include <string>
#include <vector>

namespace biyos::test
{

struct Case
{
    std::string name;
    linalg::Pattern pattern;
    linalg::Permutation permutation;
};

linalg::Permutation natural_of(Index size);
linalg::Permutation amd_of(const linalg::Pattern &pattern);
linalg::Permutation postordered(const Case &item);
std::vector<Case> cases();

}
