#pragma once

#include "core/numbers.hpp"
#include "linalg/quotient/estimates.hpp"
#include "linalg/quotient/graph.hpp"
#include "linalg/quotient/groups.hpp"
#include "linalg/quotient/marks.hpp"

#include <cstdint>
#include <span>
#include <vector>

namespace biyos::linalg::quotient
{

enum class Side : std::uint8_t
{
    Nodes,
    Elements,
};

bool counted(const Graph &graph, const Marks &inside, Index element) noexcept;
Side cheaper(const Graph &graph, const Estimates &estimates, const Marks &inside, Index pivot);

class Externals
{
  public:
    void prepare(Index size);
    void renew() noexcept;
    Offset subtract(const Graph &graph, const Groups &groups, Index node) noexcept;
    Offset add(const Graph &graph, const Groups &groups, const Marks &inside, Index node) noexcept;
    Offset of(Index element) const noexcept;

  private:
    Marks met_;
    std::vector<Offset> outside_;
};

inline bool counted(const Graph &graph, const Marks &inside, Index element) noexcept
{
    return graph.state(element) == State::Element && !inside.has(element);
}

inline Offset Externals::of(Index element) const noexcept
{
    return outside_[to_size(element)];
}

inline Offset Externals::subtract(const Graph &graph, const Groups &groups, Index node) noexcept
{
    const std::span<const Index> elements = graph.elements(node);
    for (const Index element : elements)
    {
        if (graph.state(element) != State::Element)
        {
            continue;
        }
        if (!met_.has(element))
        {
            met_.set(element);
            outside_[to_size(element)] = groups.weight(element);
        }
        outside_[to_size(element)] -= groups.weight(node);
    }
    return to_offset(elements.size());
}

}
