#include "tree/bricks.hpp"

#include "core/bricks/registry.hpp"
#include "core/options/lookup.hpp"
#include "tree/select/best.hpp"
#include "tree/select/select.hpp"

#include <memory>

namespace biyos::tree
{

namespace
{

std::unique_ptr<NodeSelector> make_best(const Lookup &)
{
    return std::make_unique<Best>();
}

}

void add_bricks(Registry &registry)
{
    registry.add<NodeSelector>("best", {}, make_best);
}

}
