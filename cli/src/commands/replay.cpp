#include "commands/commands.hpp"
#include "errors.hpp"
#include "handles.hpp"
#include "options.hpp"
#include "solving/solve.hpp"

#include <span>
#include <string>
#include <vector>

namespace biyos::cli
{

void replay(BIYOS_env *env, const Arguments &args)
{
    if (args.operands.empty())
    {
        throw Usage{.problem = "replay takes REPRO then name=value options"};
    }
    const std::string &file = args.operands[0];
    const std::vector<Setting> settings = settings_of(env, std::span(args.operands).subspan(1));
    BIYOS_model *raw_model = nullptr;
    ensure(BIYOS_readrepro(env, file.c_str(), &raw_model));
    const Model mdl(raw_model);
    set_options(env, settings);
    set_options(mdl.get(), settings);
    solve_model(env, mdl.get(), args.output);
}

}
