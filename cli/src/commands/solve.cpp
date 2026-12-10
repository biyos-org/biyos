#include "solving/solve.hpp"
#include "commands/commands.hpp"
#include "errors.hpp"
#include "formats.hpp"
#include "models.hpp"
#include "options.hpp"

#include <span>
#include <string>
#include <vector>

namespace biyos::cli
{

void solve(BIYOS_env *env, const Arguments &args)
{
    if (args.operands.empty())
    {
        throw Usage{.problem = "solve takes FILE then name=value options"};
    }
    const std::string &file = args.operands[0];
    const BIYOS_int format = read_format(file, args.format);
    const std::vector<Setting> settings = settings_of(env, std::span(args.operands).subspan(1));
    set_options(env, settings);
    const Model mdl = read_model(env, file, format);
    set_options(mdl.get(), settings);
    solve_model(env, mdl.get(), args.output);
}

}
