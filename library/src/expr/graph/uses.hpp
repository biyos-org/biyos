#pragma once

#include "core/numbers.hpp"
#include "expr/graph/graph.hpp"

#include <cstdint>
#include <vector>

namespace biyos
{

class Uses
{
  public:
    Uses() = default;
    explicit Uses(const Graph &graph);

    Offset size() const noexcept;
    bool shared(Offset node) const noexcept;
    void extend(const Graph &graph);

  private:
    void add(const Graph &graph, Offset node);

    std::vector<std::uint8_t> counts_;
};

}
