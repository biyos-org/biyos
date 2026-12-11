#include "capi/bricks/reader.hpp"

#include "biyos/biyos.h"
#include "capi/bricks/bricks.hpp"
#include "capi/bricks/builtin.hpp"
#include "capi/bricks/solver.hpp"
#include "capi/utils/entry.hpp"
#include "capi/utils/table.hpp"
#include "core/env/env.hpp"
#include "core/env/error.hpp"
#include "linalg/factor/factor.hpp"

#include <algorithm>
#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

namespace biyos::capi
{

namespace
{

constexpr std::size_t kReadable = offsetof(BIYOS_ldl, getflg);

Builtin &builtin_of(std::vector<Builtin> &builtins, std::string_view name)
{
    const auto found = std::ranges::find(builtins, name, &Builtin::name);
    if (found == builtins.end())
    {
        throw Error(ErrorKind::Internal,
                    "linear solver '" + std::string(name) + "'",
                    "has no record");
    }
    return *found;
}

}

void read_solver(Env &core, BIYOS_env *env, const char *name, BIYOS_ldl *table, void **data)
{
    const std::string_view given(require(name, "name"));
    require(data, "data");
    const Registry &registry = core.registry();
    const auto *user = registry.factory_of<linalg::LinearSolver, Adapted<UserSolver>>(given);
    if (user != nullptr)
    {
        write_table(user->bound.table, table, kReadable);
        *data = user->bound.data;
        return;
    }
    Builtin &builtin = builtin_of(env->builtins, given);
    write_table(builtin_table(), table, kReadable);
    *data = &builtin;
}

}
