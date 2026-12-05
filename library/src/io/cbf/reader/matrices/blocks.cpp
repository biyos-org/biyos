#include "io/cbf/reader/matrices/blocks.hpp"

#include "core/numbers.hpp"
#include "core/numeric/limits.hpp"
#include "core/text/text.hpp"
#include "core/triangle/triangle.hpp"
#include "expr/forms/terms.hpp"
#include "io/cbf/coordinates.hpp"
#include "io/cbf/reader/body.hpp"
#include "io/cbf/reader/instance.hpp"
#include "io/utils/records.hpp"
#include "io/utils/report.hpp"

#include <algorithm>
#include <cmath>
#include <string>
#include <string_view>
#include <unordered_set>
#include <vector>

namespace biyos::cbf
{

namespace
{

using triangle::Cell;
using triangle::n_cells;
using Seen = std::unordered_set<Offset>;

struct Coordinate
{
    Index index;
    const Matrix &matrix;
    Cell cell;

    Offset slot() const noexcept { return matrix.first + triangle::slot_of(matrix.order, cell); }
};

std::vector<Matrix> matrices_of(Body &body)
{
    const Index count = body.count(body.next(1)[0]);
    std::vector<Matrix> matrices;
    Offset first = 0;
    for (Index k = 0; k < count; ++k)
    {
        const Index order = body.count(body.next(1)[0]);
        if (order == 0)
        {
            bad_file(body.lines(), "a matrix has order 0");
        }
        if (n_cells(order) > kLargestIndex - first)
        {
            bad_file(body.lines(),
                     "the matrices hold more than " + text_of(kLargestIndex) + " cells");
        }
        matrices.push_back(Matrix{.order = order,
                                  .first = static_cast<Index>(first),
                                  .line = body.lines().number()});
        first += n_cells(order);
    }
    return matrices;
}

Coordinate coordinate_in(const Body &body,
                         std::string_view field,
                         Fields cell,
                         const std::vector<Matrix> &matrices,
                         std::string_view noun)
{
    const Index index = body.index(field, to_index(matrices.size()), noun);
    const Matrix &matrix = matrices[to_size(index)];
    const Index row = body.index(cell[0], matrix.order, "matrix row");
    const Index column = body.index(cell[1], matrix.order, "matrix column");
    return Coordinate{
        .index = index,
        .matrix = matrix,
        .cell = Cell{.row = (std::max)(row, column), .column = (std::min)(row, column)},
    };
}

std::string place_of(std::string_view noun, const Coordinate &coordinate)
{
    const Cell cell = coordinate.cell;
    return std::string(noun) + " " + text_of(coordinate.index) + " cell (" + text_of(cell.row) +
           ", " + text_of(cell.column) + ")";
}

void mark(const Body &body, Seen &seen, Offset key, const std::string &place)
{
    if (!seen.insert(key).second)
    {
        bad_file(body.lines(), "repeats the coefficient of " + place);
    }
}

Real doubled_in(const Body &body, std::string_view field, Cell cell)
{
    const Real value = doubled(cell, body.value(field));
    if (!std::isfinite(value))
    {
        bad_file(body.lines(), quote(field) + " overflows once doubled");
    }
    return value;
}

Real scaled_in(const Body &body, std::string_view field, Cell cell)
{
    const Real value = triangle::scaled(cell, body.value(field));
    if (!std::isfinite(value))
    {
        bad_file(body.lines(), quote(field) + " overflows once scaled");
    }
    return value;
}

Index variable_of(const Instance &instance, const Coordinate &coordinate) noexcept
{
    return static_cast<Index>(to_offset(instance.variables.size()) + coordinate.slot());
}

}

Offset n_cells_in(const std::vector<Matrix> &matrices) noexcept
{
    if (matrices.empty())
    {
        return 0;
    }
    return matrices.back().first + n_cells(matrices.back().order);
}

void read_matrix_variables(Body &body, Instance &instance)
{
    instance.matrix_variables = matrices_of(body);
}

void read_matrix_constraints(Body &body, Instance &instance)
{
    instance.matrix_constraints = matrices_of(body);
    instance.matrix_constants.assign(to_size(n_cells_in(instance.matrix_constraints)), 0.0);
}

void read_objective_matrices(Body &body, Instance &instance)
{
    const Index count = body.count(body.next(1)[0]);
    Seen seen;
    for (Index k = 0; k < count; ++k)
    {
        const Fields fields = body.next(4);
        const Coordinate coordinate = coordinate_in(body,
                                                    fields[0],
                                                    fields.subspan(1, 2),
                                                    instance.matrix_variables,
                                                    "matrix");
        mark(body, seen, coordinate.slot(), place_of("matrix", coordinate));
        instance.objective.push_back(LinearTerm{
            .variable = variable_of(instance, coordinate),
            .coefficient = doubled_in(body, fields[3], coordinate.cell),
        });
    }
}

void read_matrices(Body &body, Instance &instance)
{
    const Index count = body.count(body.next(1)[0]);
    const auto m = to_index(instance.constants.size());
    const Offset cells = n_cells_in(instance.matrix_variables);
    Seen seen;
    for (Index k = 0; k < count; ++k)
    {
        const Fields fields = body.next(5);
        const Index row = body.index(fields[0], m, "row");
        const Coordinate coordinate = coordinate_in(body,
                                                    fields[1],
                                                    fields.subspan(2, 2),
                                                    instance.matrix_variables,
                                                    "matrix");
        const std::string place = "row " + text_of(row) + " at " + place_of("matrix", coordinate);
        mark(body, seen, row * cells + coordinate.slot(), place);
        instance.entries.push_back(Entry{
            .row = row,
            .column = variable_of(instance, coordinate),
            .value = doubled_in(body, fields[4], coordinate.cell),
            .line = body.lines().number(),
        });
    }
}

void read_matrix_terms(Body &body, Instance &instance)
{
    const Index count = body.count(body.next(1)[0]);
    const auto n = to_index(instance.variables.size());
    Seen seen;
    for (Index k = 0; k < count; ++k)
    {
        const Fields fields = body.next(5);
        const Index j = body.index(fields[1], n, "variable");
        const Coordinate coordinate = coordinate_in(body,
                                                    fields[0],
                                                    fields.subspan(2, 2),
                                                    instance.matrix_constraints,
                                                    "matrix constraint");
        const std::string place =
            "variable " + text_of(j) + " at " + place_of("matrix constraint", coordinate);
        mark(body, seen, coordinate.slot() * n + j, place);
        instance.matrix_entries.push_back(Entry{
            .row = static_cast<Index>(coordinate.slot()),
            .column = j,
            .value = scaled_in(body, fields[4], coordinate.cell),
            .line = body.lines().number(),
        });
    }
}

void read_matrix_constants(Body &body, Instance &instance)
{
    const Index count = body.count(body.next(1)[0]);
    Seen seen;
    for (Index k = 0; k < count; ++k)
    {
        const Fields fields = body.next(4);
        const Coordinate coordinate = coordinate_in(body,
                                                    fields[0],
                                                    fields.subspan(1, 2),
                                                    instance.matrix_constraints,
                                                    "matrix constraint");
        mark(body, seen, coordinate.slot(), place_of("matrix constraint", coordinate));
        instance.matrix_constants[to_size(coordinate.slot())] =
            scaled_in(body, fields[3], coordinate.cell);
    }
}

}
