#include "registered.hpp"

#include "core/options/lookup.hpp"
#include "presolve/reduce/reduce.hpp"
#include "solver/bricks.hpp"

#include <memory>
#include <string_view>

namespace biyos::test
{

Registered::Registered()
{
    solver::add_bricks(env_.registry(), env_.pool());
}

std::unique_ptr<presolve::Presolver> Registered::made(std::string_view name) const
{
    return env_.registry().make<presolve::Presolver>(name, Lookup(env_.options()));
}

std::unique_ptr<Env> presolve_env()
{
    auto env = std::make_unique<Env>();
    solver::add_bricks(env->registry(), env->pool());
    return env;
}

}
