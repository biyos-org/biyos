#include "io/cbf/reader/instance.hpp"

#include "core/numbers.hpp"
#include "core/numeric/limits.hpp"
#include "core/text/text.hpp"
#include "core/triangle/triangle.hpp"
#include "expr/forms/terms.hpp"
#include "io/cbf/domains.hpp"
#include "io/cbf/reader/matrices/blocks.hpp"
#include "io/cbf/reader/matrices/functions.hpp"
#include "io/utils/report.hpp"
#include "model/model.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <numeric>
#include <span>
#include <string>
#include <tuple>
#include <variant>
#include <vector>

namespace biyos::cbf
{

namespace
{

std::string at(const std::string &file, std::size_t line)
{
    return "file '" + file + "' line " + text_of(line);
}

bool before(const Entry &a, const Entry &b) noexcept
{
    return std::tie(a.row, a.column, a.line) < std::tie(b.row, b.column, b.line);
}

bool same(const Entry &a, const Entry &b) noexcept
{
    return a.row == b.row && a.column == b.column;
}

void add_matrix_variables(Model &model, const Instance &instance, const std::string &file)
{
    const Offset cells = n_cells_in(instance.matrix_variables);
    if (cells > kLargestIndex - to_offset(instance.variables.size()))
    {
        bad_file("file '" + file + "'", "holds more than " + text_of(kLargestIndex) + " variables");
    }
    const Variable unbounded{.kind = VariableKind::Continuous,
                             .lower = lower_of(Linear::Free),
                             .upper = upper_of(Linear::Free)};
    model.add_variables(std::vector<Variable>(to_size(cells), unbounded));
}

void sort_entries(std::vector<Entry> &entries, const std::string &file)
{
    std::ranges::sort(entries, before);
    const auto repeat = std::ranges::adjacent_find(entries, same);
    if (repeat != entries.end())
    {
        const Entry &entry = *(repeat + 1);
        const std::string place =
            "row " + text_of(entry.row) + " variable " + text_of(entry.column);
        bad_file(at(file, entry.line), "repeats the coefficient at " + place);
    }
}

Index n_members(const Instance &instance) noexcept
{
    Index members = 0;
    for (const Block &block : instance.columns)
    {
        members += std::holds_alternative<Conic>(block.domain) ? block.size : 0;
    }
    return members;
}

void append_rows(const Instance &instance,
                 std::vector<Offset> &starts,
                 std::vector<LinearTerm> &terms)
{
    auto entry = instance.entries.begin();
    for (std::size_t row = 0; row < instance.constants.size(); ++row)
    {
        for (; entry != instance.entries.end() && to_size(entry->row) == row; ++entry)
        {
            terms.push_back(LinearTerm{.variable = entry->column, .coefficient = entry->value});
        }
        starts.push_back(to_offset(terms.size()));
    }
}

void append_members(const Instance &instance,
                    std::vector<Offset> &starts,
                    std::vector<LinearTerm> &terms)
{
    Index first = 0;
    for (const Block &block : instance.columns)
    {
        for (Index k = 0; std::holds_alternative<Conic>(block.domain) && k < block.size; ++k)
        {
            terms.push_back(LinearTerm{.variable = first + k, .coefficient = 1.0});
            starts.push_back(to_offset(terms.size()));
        }
        first += block.size;
    }
}

void add_functions(Model &model, Instance &instance, const std::string &file)
{
    sort_entries(instance.entries, file);
    std::ranges::sort(instance.objective, {}, &LinearTerm::variable);
    const Index members = n_members(instance);
    std::vector<Real> constants = instance.constants;
    constants.push_back(instance.constant);
    constants.resize(constants.size() + to_size(members), 0.0);
    std::vector<Offset> starts{0};
    starts.reserve(constants.size() + 1);
    std::vector<LinearTerm> terms;
    terms.reserve(instance.entries.size() + instance.objective.size() + to_size(members));
    append_rows(instance, starts, terms);
    terms.insert(terms.end(), instance.objective.begin(), instance.objective.end());
    starts.push_back(to_offset(terms.size()));
    append_members(instance, starts, terms);
    append_matrix_functions(instance, constants, starts, terms);
    model.add_functions(constants, starts, std::move(terms));
}

void add_constraints(Model &model, const Instance &instance)
{
    std::vector<Constraint> constraints;
    Index first = 0;
    for (const Block &block : instance.rows)
    {
        const Linear *linear = std::get_if<Linear>(&block.domain);
        for (Index k = 0; linear != nullptr && k < block.size; ++k)
        {
            constraints.push_back(Constraint{
                .function = first + k,
                .lower = lower_of(*linear),
                .upper = upper_of(*linear),
            });
        }
        first += block.size;
    }
    model.add_constraints(constraints);
}

std::span<const Real> parameters_of(const Instance &instance, const Conic &conic)
{
    if (conic.table == kNoTable)
    {
        return {};
    }
    const auto &tables = conic.kind == ConeKind::DualPower ? instance.duals : instance.powers;
    return tables[to_size(conic.table)];
}

void add_cone(Model &model,
              ConeKind kind,
              std::span<const Index> functions,
              std::span<const Real> parameters)
{
    const std::array<Offset, 2> starts{0, to_offset(functions.size())};
    const std::array<Offset, 2> parameter_starts{0, to_offset(parameters.size())};
    model.add_cones(std::span(&kind, 1), starts, functions, parameter_starts, parameters);
}

class Cones
{
  public:
    Cones(Model &model, const Instance &instance, const std::string &file) noexcept
        : model_(model), instance_(instance), file_(file)
    {
    }

    void add_columns(Index first)
    {
        for (const Block &block : instance_.columns)
        {
            if (const Conic *conic = std::get_if<Conic>(&block.domain))
            {
                add_block(block, *conic, first);
                first += block.size;
            }
        }
    }

    void add_rows()
    {
        Index first = 0;
        for (const Block &block : instance_.rows)
        {
            if (const Conic *conic = std::get_if<Conic>(&block.domain))
            {
                add_block(block, *conic, first);
            }
            first += block.size;
        }
    }

    Index add_matrices(const std::vector<Matrix> &matrices, Index first)
    {
        for (const Matrix &matrix : matrices)
        {
            const auto size = static_cast<Index>(triangle::n_cells(matrix.order));
            add_range(ConeKind::Semidefinite, {}, first, size, matrix.line);
            first += size;
        }
        return first;
    }

  private:
    void add_block(const Block &block, const Conic &conic, Index first)
    {
        add_range(conic.kind, parameters_of(instance_, conic), first, block.size, block.line);
    }

    void add_range(ConeKind kind,
                   std::span<const Real> parameters,
                   Index first,
                   Index size,
                   std::size_t line)
    {
        functions_.resize(to_size(size));
        std::iota(functions_.begin(), functions_.end(), first);
        checked(at(file_, line), [&] { add_cone(model_, kind, functions_, parameters); });
    }

    Model &model_;
    const Instance &instance_;
    const std::string &file_;
    std::vector<Index> functions_;
};

}

Model model_of(Instance &instance, const std::string &file)
{
    Model model;
    model.add_variables(instance.variables);
    add_matrix_variables(model, instance, file);
    add_functions(model, instance, file);
    add_constraints(model, instance);
    Cones cones(model, instance, file);
    const Index first = to_index(instance.constants.size()) + 1;
    cones.add_columns(first);
    cones.add_rows();
    const Index next = cones.add_matrices(instance.matrix_variables, first + n_members(instance));
    cones.add_matrices(instance.matrix_constraints, next);
    Objective objective = default_objective(to_index(instance.constants.size()), 0);
    objective.sense = instance.sense;
    model.add_objectives(std::span(&objective, 1));
    return model;
}

}
