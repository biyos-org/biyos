#include "commands/commands.hpp"
#include "errors.hpp"

#include <cstdio>

namespace biyos::cli
{

void version(BIYOS_env *, const Arguments &args)
{
    if (!args.operands.empty())
    {
        throw Usage{.problem = "version takes no operand"};
    }
    BIYOS_int major = 0;
    BIYOS_int minor = 0;
    BIYOS_int patch = 0;
    BIYOS_version(&major, &minor, &patch);
    std::printf("%d.%d.%d\n", major, minor, patch);
}

}
