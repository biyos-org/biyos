#include "solving/solve.hpp"

#include "errors.hpp"
#include "handles.hpp"
#include "solving/outcome.hpp"
#include "solving/point.hpp"

namespace biyos::cli
{

void solve_model(BIYOS_model *mdl, const std::string &output)
{
    BIYOS_result *raw_result = nullptr;
    ensure(BIYOS_solve(mdl, &raw_result));
    const Result res(raw_result);
    print_outcome(res.get());
    if (!output.empty())
    {
        write_point(mdl, res.get(), output);
    }
}

}
