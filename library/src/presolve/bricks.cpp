#include "presolve/bricks.hpp"

#include "core/bricks/registry.hpp"
#include "core/options/lookup.hpp"
#include "presolve/reduce/fixed.hpp"
#include "presolve/reduce/reduce.hpp"

#include <memory>

namespace biyos::presolve
{

namespace
{

std::unique_ptr<Presolver> make_fixed(const Lookup &)
{
    return std::make_unique<Fixed>();
}

}

void add_bricks(Registry &registry)
{
    registry.add<Presolver>("fixed", {}, make_fixed);
}

}
