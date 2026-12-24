#include "simplex/bricks.hpp"

#include "core/bricks/registry.hpp"
#include "core/options/lookup.hpp"
#include "simplex/pricing/dse.hpp"
#include "simplex/pricing/pricing.hpp"
#include "simplex/ratio/flip.hpp"
#include "simplex/ratio/ratio.hpp"

#include <memory>

namespace biyos::simplex
{

namespace
{

std::unique_ptr<Pricing> make_dse(const Lookup &)
{
    return std::make_unique<Dse>();
}

std::unique_ptr<Ratio> make_flip(const Lookup &lookup)
{
    return std::make_unique<Flip>(lookup);
}

}

void add_bricks(Registry &registry)
{
    registry.add<Pricing>("dse", {}, make_dse);
    registry.add<Ratio>("flip", {}, make_flip);
}

}
