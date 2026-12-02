#pragma once

#include "core/numbers.hpp"
#include "linalg/sparse/pattern.hpp"
#include "linalg/symbolic/analyse.hpp"

#include <span>
#include <vector>

namespace biyos::linalg::numeric
{

struct Entry
{
    Index row;
    Index column;
    Offset source;
};

class Entries
{
  public:
    Entries() = default;
    Entries(const Pattern &pattern, const symbolic::Tree &tree);

    std::span<const Entry> of(Index node) const noexcept;

  private:
    std::vector<Offset> starts_;
    std::vector<Entry> entries_;
};

}
