#include "simplex/bricks.hpp"

#include "core/bricks/registry.hpp"
#include "core/options/lookup.hpp"
#include "simplex/pricing/dse.hpp"
#include "simplex/pricing/pricing.hpp"

#include <memory>

namespace biyos::simplex
{

namespace
{

std::unique_ptr<Pricing> make_dse(const Lookup &)
{
    return std::make_unique<Dse>();
}

}

void add_bricks(Registry &registry)
{
    registry.add<Pricing>("dse", {}, make_dse);
}

}
