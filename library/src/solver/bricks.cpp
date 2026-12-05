#include "solver/bricks.hpp"

#include "core/bricks/registry.hpp"
#include "core/env/pool.hpp"
#include "linalg/bricks.hpp"

namespace biyos::solver
{

void add_bricks(Registry &registry, Pool &pool)
{
    linalg::add_bricks(registry, pool);
}

}
