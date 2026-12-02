#pragma once

#include "core/numbers.hpp"
#include "linalg/numeric/store.hpp"
#include "linalg/symbolic/analyse.hpp"
#include "linalg/symbolic/assembly.hpp"
#include "linalg/symbolic/statistics.hpp"

#include <vector>

namespace biyos::linalg::numeric
{

class Census
{
  public:
    void reserve(Index size, Index nodes);
    symbolic::Statistics take(const symbolic::Tree &tree, const Store &store, Offset stack);

  private:
    std::vector<symbolic::Node> nodes_;
    std::vector<Index> counts_;
};

}
