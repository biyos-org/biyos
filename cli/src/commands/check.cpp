#include "commands/commands.hpp"
#include "errors.hpp"
#include "formats.hpp"
#include "models.hpp"

#include <array>
#include <cstddef>
#include <cstdio>
#include <string>

namespace biyos::cli
{

namespace
{

using Counter = BIYOS_status (*)(const BIYOS_model *mdl, BIYOS_index *n);

struct Family
{
    const char *label;
    Counter count;
};

constexpr std::array kFamilies = {
    Family{.label = "variables", .count = BIYOS_getnvar},
    Family{.label = "functions", .count = BIYOS_getnfun},
    Family{.label = "constraints", .count = BIYOS_getncon},
    Family{.label = "objectives", .count = BIYOS_getnobj},
    Family{.label = "indicators", .count = BIYOS_getnind},
    Family{.label = "sos", .count = BIYOS_getnsos},
    Family{.label = "piecewise", .count = BIYOS_getnpwl},
    Family{.label = "cones", .count = BIYOS_getncone},
    Family{.label = "complementarity", .count = BIYOS_getnccon},
};

}

void check(BIYOS_env *env, const Arguments &args)
{
    if (args.operands.size() != 1)
    {
        throw Usage{.problem = "check takes FILE"};
    }
    const std::string &file = args.operands[0];
    const BIYOS_int format = read_format(file, args.format);
    ensure(BIYOS_setenvintopt(env, BIYOS_OPT_CHK, BIYOS_CHK_FULL));
    const Model mdl = read_model(env, file, format);
    std::array<BIYOS_index, kFamilies.size()> counts{};
    for (std::size_t k = 0; k < kFamilies.size(); ++k)
    {
        ensure(kFamilies[k].count(mdl.get(), &counts[k]));
    }
    for (std::size_t k = 0; k < kFamilies.size(); ++k)
    {
        std::printf("%s %d\n", kFamilies[k].label, counts[k]);
    }
}

}
