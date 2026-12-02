#pragma once

#include "core/numbers.hpp"
#include "linalg/numeric/store.hpp"
#include "linalg/sparse/block.hpp"

#include <cstdint>
#include <span>
#include <vector>

namespace biyos::test
{

linalg::Block restored(const linalg::numeric::Store &store);
std::vector<std::uint64_t> stored_bits(const linalg::numeric::Store &store);
std::vector<Index> stored_indices(const linalg::numeric::Store &store);
linalg::Block scaled(const linalg::Block &dense, std::span<const Real> scale);

}
