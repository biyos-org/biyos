#pragma once

#include "core/numbers.hpp"
#include "core/numeric/tolerances.hpp"
#include "linalg/factor/factor.hpp"
#include "linalg/sparse/block.hpp"
#include "linalg/sparse/matrix.hpp"

#include <cstdint>
#include <vector>

namespace biyos::test
{

constexpr Index kSides = linalg::LinearSolver::kPanel + 3;

linalg::Block sides(Index n, Index count);
linalg::Block applied(const linalg::Matrix &a, const linalg::Block &x);
linalg::Block column_of(const linalg::Block &b, Index j);
std::vector<std::uint64_t> bits_of(const linalg::Block &block);
void expect_close(const Tolerances &tolerances, const linalg::Block &a, const linalg::Block &b);

}
