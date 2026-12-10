#include "solving/solve.hpp"

#include "errors.hpp"
#include "handles.hpp"
#include "solving/interrupt.hpp"
#include "solving/outcome.hpp"
#include "solving/point.hpp"

namespace biyos::cli
{

namespace
{

Result solved(BIYOS_env *env, BIYOS_model *mdl)
{
    const Interrupt interrupt(env);
    BIYOS_result *raw_result = nullptr;
    ensure(BIYOS_solve(mdl, &raw_result));
    return Result(raw_result);
}

}

void solve_model(BIYOS_env *env, BIYOS_model *mdl, const std::string &output)
{
    const Result res = solved(env, mdl);
    print_outcome(res.get());
    if (!output.empty())
    {
        write_point(mdl, res.get(), output);
    }
}

}
