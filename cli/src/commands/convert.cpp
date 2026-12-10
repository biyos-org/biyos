#include "commands/commands.hpp"
#include "errors.hpp"
#include "formats.hpp"
#include "handles.hpp"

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
    const BIYOS_int from = args.format.empty() ? format_of(in) : format_named(args.format);
    const BIYOS_int to = format_of(out);
    BIYOS_model *raw_model = nullptr;
    ensure(BIYOS_readmdl(env, in.c_str(), from, &raw_model));
    const Model mdl(raw_model);
    ensure(BIYOS_writemdl(mdl.get(), out.c_str(), to));
}

}
