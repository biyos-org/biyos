#include "io/cbf/writer/matrices/blocks.hpp"

#include "core/numbers.hpp"
#include "core/numeric/identical.hpp"
#include "core/text/text.hpp"
#include "core/triangle/triangle.hpp"
#include "expr/forms/terms.hpp"
#include "io/cbf/coordinates.hpp"
#include "io/cbf/writer/columns.hpp"
#include "io/cbf/writer/matrices/variables.hpp"
#include "io/cbf/writer/rows.hpp"
#include "model/model.hpp"

#include <algorithm>
#include <cstddef>
#include <ostream>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace biyos::cbf
{

namespace
{

using triangle::Cell;
using Lines = std::vector<std::string>;

void print_section(std::ostream &output, std::string_view keyword, const Lines &lines)
{
    if (lines.empty())
    {
        return;
    }
    output << keyword << '\n' << lines.size() << '\n';
    for (const std::string &line : lines)
    {
        output << line << '\n';
    }
    output << '\n';
}

std::string cell_text(Cell cell)
{
    return text_of(cell.row) + " " + text_of(cell.column);
}

std::string term_text(const Columns &columns, const LinearTerm &term)
{
    const auto &matrices = columns.matrix_variables;
    const auto past = std::ranges::upper_bound(matrices, term.variable, {}, &MatrixVariable::first);
    const MatrixVariable &matrix = *(past - 1);
    const auto index = to_index(static_cast<std::size_t>(past - matrices.begin()) - 1);
    const Cell cell = triangle::cell_of(matrix.order, term.variable - matrix.first);
    return text_of(index) + " " + cell_text(cell) + " " + text_of(halved(cell, term.coefficient));
}

}

std::vector<Index> matrix_constraints_of(const Model &model, const Columns &columns)
{
    std::vector<Index> matrices;
    const auto kinds = model.cone_kinds(0, model.n_cones());
    for (Index cone = 0; cone < model.n_cones(); ++cone)
    {
        if (kinds[to_size(cone)] == ConeKind::Semidefinite && !columns.conic[to_size(cone)])
        {
            matrices.push_back(cone);
        }
    }
    return matrices;
}

void print_matrix_variables(std::ostream &output, std::span<const MatrixVariable> matrices)
{
    Lines lines;
    for (const MatrixVariable &matrix : matrices)
    {
        lines.push_back(text_of(matrix.order));
    }
    print_section(output, "PSDVAR", lines);
}

void print_matrix_constraints(std::ostream &output,
                              const Model &model,
                              std::span<const Index> matrices)
{
    Lines lines;
    for (const Index cone : matrices)
    {
        lines.push_back(text_of(order_in(model, cone)));
    }
    print_section(output, "PSDCON", lines);
}

void print_objective_matrices(std::ostream &output, const Model &model, const Columns &columns)
{
    if (model.n_objectives() == 0)
    {
        return;
    }
    const Index function = model.objective(0).function;
    Lines lines;
    for (const LinearTerm &term : model.linear_terms(function, function + 1))
    {
        if (in_matrix(columns, term.variable))
        {
            lines.push_back(term_text(columns, term));
        }
    }
    print_section(output, "OBJFCOORD", lines);
}

void print_matrices(std::ostream &output,
                    const Model &model,
                    const Columns &columns,
                    const Rows &rows)
{
    Lines lines;
    for (std::size_t i = 0; i < rows.rows.size(); ++i)
    {
        const Index function = rows.rows[i].function;
        if (function == kNone)
        {
            continue;
        }
        for (const LinearTerm &term : model.linear_terms(function, function + 1))
        {
            if (in_matrix(columns, term.variable))
            {
                lines.push_back(text_of(i) + " " + term_text(columns, term));
            }
        }
    }
    print_section(output, "FCOORD", lines);
}

void print_matrix_terms(std::ostream &output, const Model &model, std::span<const Index> matrices)
{
    Lines lines;
    for (std::size_t i = 0; i < matrices.size(); ++i)
    {
        const Index cone = matrices[i];
        auto cell = triangle::Cells(order_in(model, cone)).begin();
        for (const Index function : model.cone_functions(cone, cone + 1))
        {
            for (const LinearTerm &term : model.linear_terms(function, function + 1))
            {
                lines.push_back(text_of(i) + " " + text_of(term.variable) + " " + cell_text(*cell) +
                                " " + text_of(triangle::unscaled(*cell, term.coefficient)));
            }
            ++cell;
        }
    }
    print_section(output, "HCOORD", lines);
}

void print_matrix_constants(std::ostream &output,
                            const Model &model,
                            std::span<const Index> matrices)
{
    Lines lines;
    for (std::size_t i = 0; i < matrices.size(); ++i)
    {
        const Index cone = matrices[i];
        auto cell = triangle::Cells(order_in(model, cone)).begin();
        for (const Index function : model.cone_functions(cone, cone + 1))
        {
            const Real constant = model.constant(function);
            if (!identical(constant, 0.0))
            {
                lines.push_back(text_of(i) + " " + cell_text(*cell) + " " +
                                text_of(triangle::unscaled(*cell, constant)));
            }
            ++cell;
        }
    }
    print_section(output, "DCOORD", lines);
}

}
