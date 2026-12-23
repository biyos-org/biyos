#pragma once

#include "core/events/stream.hpp"
#include "core/numbers.hpp"
#include "core/stopping/stopping.hpp"
#include "tree/search.hpp"
#include "tree/store.hpp"

#include <cstdint>
#include <optional>

namespace biyos::tree
{

struct Visit
{
    const Node &node;
    std::optional<std::uint64_t> parent;
    const Bounds &bounds;
    const Evaluation &evaluation;
    Index split;
    const stopping::Tree &tree;
};

void announce(Stream stream, const Visit &visit) noexcept;

}
