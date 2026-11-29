#include "linalg/bricks.hpp"

#include "core/bricks/registry.hpp"
#include "core/options/lookup.hpp"
#include "linalg/order/amd.hpp"
#include "linalg/order/natural.hpp"
#include "linalg/order/order.hpp"

#include <memory>

namespace biyos::linalg
{

namespace
{

std::unique_ptr<Ordering> make_natural(const Lookup &)
{
    return std::make_unique<Natural>();
}

std::unique_ptr<Ordering> make_amd(const Lookup &)
{
    return std::make_unique<Amd>();
}

}

void add_bricks(Registry &registry)
{
    registry.add<Ordering>("natural", {}, make_natural);
    registry.add<Ordering>("amd", {}, make_amd);
}

}
