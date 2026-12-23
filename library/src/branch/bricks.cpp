#include "branch/bricks.hpp"

#include "branch/fractional.hpp"
#include "branch/rule.hpp"
#include "core/bricks/registry.hpp"
#include "core/options/lookup.hpp"

#include <memory>

namespace biyos::branch
{

namespace
{

std::unique_ptr<BranchingRule> make_fractional(const Lookup &)
{
    return std::make_unique<Fractional>();
}

}

void add_bricks(Registry &registry)
{
    registry.add<BranchingRule>("fractional", {}, make_fractional);
}

}
