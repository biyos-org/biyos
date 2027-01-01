#pragma once

#include "core/numbers.hpp"
#include "linalg/symbolic/assembly.hpp"
#include "linalg/symbolic/fronts.hpp"

#include <span>
#include <vector>

namespace biyos::linalg::symbolic
{

struct Source
{
    Index node;
    Index from;
    Index to;
};

class Sources
{
  public:
    Sources(std::vector<Offset> starts, std::vector<Source> items) noexcept;

    std::span<const Source> of(Index node) const noexcept;

  private:
    std::vector<Offset> starts_;
    std::vector<Source> items_;
};

Offset triangle_of(Index order) noexcept;
bool replaces(Offset held, Index below) noexcept;
Sources postpone(std::span<Node> nodes, const Fronts &fronts);

}
