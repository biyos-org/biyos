#include "commands/commands.hpp"
#include "errors.hpp"
#include "formats.hpp"
#include "models.hpp"

#include <string>

namespace biyos::cli
{

void convert(BIYOS_env *env, const Arguments &args)
{
    if (args.operands.size() != 2)
    {
        throw Usage{.problem = "convert takes IN and OUT"};
    }
    const std::string &in = args.operands[0];
    const std::string &out = args.operands[1];
    const BIYOS_int from = read_format(in, args.format);
    const BIYOS_int to = format_of(out);
    const Model mdl = read_model(env, in, from);
    ensure(BIYOS_writemdl(mdl.get(), out.c_str(), to));
}

}
