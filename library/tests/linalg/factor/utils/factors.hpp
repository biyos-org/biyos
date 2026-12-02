#pragma once

#include "core/numbers.hpp"
#include "linalg/numeric/store.hpp"
#include "linalg/sparse/block.hpp"

#include <span>

namespace biyos::test
{

linalg::Block restored(const linalg::numeric::Store &store);
linalg::Block scaled(const linalg::Block &dense, std::span<const Real> scale);

}
