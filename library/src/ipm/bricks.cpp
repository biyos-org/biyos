#include "ipm/bricks.hpp"

#include "core/bricks/registry.hpp"
#include "core/options/lookup.hpp"
#include "ipm/correct/correct.hpp"
#include "ipm/correct/fixed.hpp"
#include "ipm/kkt/augmented.hpp"
#include "ipm/kkt/kkt.hpp"
#include "linalg/refine/refine.hpp"

#include <functional>
#include <memory>

namespace biyos::ipm
{

namespace
{

std::unique_ptr<Kkt> make_augmented(const Registry &registry, const Lookup &lookup)
{
    return std::make_unique<Augmented>(registry.select<linalg::Refining>(lookup),
                                       linalg::settings_of(lookup));
}

std::unique_ptr<Correction> make_fixed(const Lookup &)
{
    return std::make_unique<Fixed>();
}

}

void add_bricks(Registry &registry)
{
    registry.add<Kkt>("augmented", {}, std::bind_front(make_augmented, std::cref(registry)));
    registry.add<Correction>("fixed", {}, make_fixed);
}

}
