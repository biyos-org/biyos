#include "io/cbf/reader/matrices/functions.hpp"

#include "core/numbers.hpp"
#include "core/triangle/triangle.hpp"
#include "expr/forms/terms.hpp"
#include "io/cbf/reader/instance.hpp"
#include "io/cbf/reader/matrices/blocks.hpp"

#include <algorithm>
#include <cstddef>
#include <tuple>
#include <vector>

namespace biyos::cbf
{

namespace
{

bool before(const Entry &a, const Entry &b) noexcept
{
    return std::tie(a.row, a.column) < std::tie(b.row, b.column);
}

void append_cells(const Instance &instance,
                  std::vector<Offset> &starts,
                  std::vector<LinearTerm> &terms)
{
    Index variable = to_index(instance.variables.size());
    for (const Matrix &matrix : instance.matrix_variables)
    {
        for (const triangle::Cell cell : triangle::Cells(matrix.order))
        {
            terms.push_back(
                LinearTerm{.variable = variable, .coefficient = triangle::scaled(cell, 1.0)});
            starts.push_back(to_offset(terms.size()));
            ++variable;
        }
    }
}

void append_rows(Instance &instance, std::vector<Offset> &starts, std::vector<LinearTerm> &terms)
{
    std::ranges::sort(instance.matrix_entries, before);
    auto entry = instance.matrix_entries.begin();
    for (std::size_t row = 0; row < instance.matrix_constants.size(); ++row)
    {
        for (; entry != instance.matrix_entries.end() && to_size(entry->row) == row; ++entry)
        {
            terms.push_back(LinearTerm{.variable = entry->column, .coefficient = entry->value});
        }
        starts.push_back(to_offset(terms.size()));
    }
}

}

void append_matrix_functions(Instance &instance,
                             std::vector<Real> &constants,
                             std::vector<Offset> &starts,
                             std::vector<LinearTerm> &terms)
{
    constants.resize(constants.size() + to_size(n_cells_in(instance.matrix_variables)), 0.0);
    constants.insert(constants.end(),
                     instance.matrix_constants.begin(),
                     instance.matrix_constants.end());
    append_cells(instance, starts, terms);
    append_rows(instance, starts, terms);
}

}
