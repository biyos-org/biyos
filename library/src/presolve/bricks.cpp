#include "presolve/bricks.hpp"

#include "core/bricks/registry.hpp"
#include "core/numeric/tolerances.hpp"
#include "core/options/lookup.hpp"
#include "presolve/reduce/duplicate.hpp"
#include "presolve/reduce/empty.hpp"
#include "presolve/reduce/fixed.hpp"
#include "presolve/reduce/free.hpp"
#include "presolve/reduce/reduce.hpp"
#include "presolve/reduce/singleton.hpp"

#include <memory>

namespace biyos::presolve
{

namespace
{

std::unique_ptr<Presolver> make_free(const Lookup &)
{
    return std::make_unique<Free>();
}

std::unique_ptr<Presolver> make_fixed(const Lookup &)
{
    return std::make_unique<Fixed>();
}

std::unique_ptr<Presolver> make_empty(const Lookup &lookup)
{
    return std::make_unique<Empty>(Tolerances(lookup));
}

std::unique_ptr<Presolver> make_singleton(const Lookup &lookup)
{
    return std::make_unique<Singleton>(Tolerances(lookup));
}

std::unique_ptr<Presolver> make_duplicate(const Lookup &lookup)
{
    return std::make_unique<Duplicate>(Tolerances(lookup));
}

}

void add_bricks(Registry &registry)
{
    registry.add<Presolver>("free", {}, make_free);
    registry.add<Presolver>("fixed", {}, make_fixed);
    registry.add<Presolver>("empty", {}, make_empty);
    registry.add<Presolver>("singleton", {}, make_singleton);
    registry.add<Presolver>("duplicate", {}, make_duplicate);
}

}
