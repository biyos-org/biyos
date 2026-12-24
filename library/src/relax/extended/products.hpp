#pragma once

#include "core/numbers.hpp"
#include "expr/forms/terms.hpp"
#include "expr/graph/graph.hpp"
#include "model/model.hpp"
#include "relax/extended/columns.hpp"

#include <span>
#include <vector>

namespace biyos::relax
{

class Products
{
  public:
    Products(const Model &model, std::span<const Index> functions, Columns &columns);

    std::vector<LinearTerm> terms_of(Index function);

  private:
    std::vector<LinearTerm> addends(Offset sum);
    LinearTerm product(Offset node);
    LinearTerm square(Offset node);
    LinearTerm term_of(Offset node);

    const Model &model_;
    Columns &columns_;
    Graph graph_;
    std::vector<Offset> roots_;
    std::vector<bool> spread_;
    std::vector<LinearTerm> terms_;
};

}
