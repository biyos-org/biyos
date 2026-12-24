#pragma once

#include "core/numbers.hpp"
#include "model/model.hpp"

#include <cstddef>
#include <span>
#include <vector>

namespace biyos::propagate
{

struct Row
{
    Index constraint;
    Index function;
    Offset root;
};

class Rows
{
  public:
    explicit Rows(const Model &model);

    std::span<const Row> all() const noexcept;
    std::span<const Index> of(Index column) const noexcept;
    std::size_t widest() const noexcept;

  private:
    std::vector<Row> rows_;
    std::vector<Offset> starts_;
    std::vector<Index> readers_;
    std::size_t widest_ = 0;
};

}
