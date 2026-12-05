#include "io/cbf/writer/tables.hpp"

#include "core/numbers.hpp"
#include "core/numeric/identical.hpp"
#include "io/cbf/domains.hpp"
#include "io/cbf/writer/columns.hpp"
#include "model/model.hpp"

#include <algorithm>
#include <cstddef>
#include <span>
#include <variant>
#include <vector>

namespace biyos::cbf
{

namespace
{

bool same(const Table &table, std::span<const Real> parameters)
{
    return std::ranges::equal(table, parameters, identical);
}

Index index_in(std::vector<Table> &tables, std::span<const Real> parameters)
{
    for (std::size_t k = 0; k < tables.size(); ++k)
    {
        if (same(tables[k], parameters))
        {
            return to_index(k);
        }
    }
    tables.emplace_back(parameters.begin(), parameters.end());
    return to_index(tables.size() - 1);
}

}

void assign_tables(const Model &model, std::span<Run> runs, Tables &tables)
{
    for (Run &run : runs)
    {
        Conic *conic = std::get_if<Conic>(&run.domain);
        if (conic == nullptr)
        {
            continue;
        }
        const auto parameters = model.cone_parameters(run.cone, run.cone + 1);
        if (conic->kind == ConeKind::Power)
        {
            conic->table = index_in(tables.powers, parameters);
        }
        if (conic->kind == ConeKind::DualPower)
        {
            conic->table = index_in(tables.duals, parameters);
        }
    }
}

}
