#include "io/cbf/writer/writer.hpp"

#include "core/events/stream.hpp"
#include "core/numbers.hpp"
#include "core/numeric/identical.hpp"
#include "core/text/text.hpp"
#include "expr/forms/terms.hpp"
#include "io/cbf/domains.hpp"
#include "io/cbf/writer/columns.hpp"
#include "io/cbf/writer/matrices/blocks.hpp"
#include "io/cbf/writer/rows.hpp"
#include "io/cbf/writer/support.hpp"
#include "io/cbf/writer/tables.hpp"
#include "io/utils/leftovers.hpp"
#include "io/utils/report.hpp"
#include "model/model.hpp"

#include <cstddef>
#include <iterator>
#include <ostream>
#include <ranges>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace biyos::cbf
{

namespace
{

const Model &supported(const Model &model)
{
    check_support(model);
    return model;
}

void print_tables(std::ostream &output, std::string_view keyword, std::span<const Table> tables)
{
    if (tables.empty())
    {
        return;
    }
    std::size_t total = 0;
    for (const Table &table : tables)
    {
        total += table.size();
    }
    output << keyword << '\n' << tables.size() << ' ' << total << '\n';
    for (const Table &table : tables)
    {
        output << table.size() << '\n';
        for (const Real value : table)
        {
            output << text_of(value) << '\n';
        }
    }
    output << '\n';
}

void print_runs(std::ostream &output, std::string_view keyword, std::span<const Run> runs)
{
    if (runs.empty())
    {
        return;
    }
    Offset total = 0;
    for (const Run &run : runs)
    {
        total += run.size;
    }
    output << keyword << '\n' << total << ' ' << runs.size() << '\n';
    for (const Run &run : runs)
    {
        output << word_of(run.domain) << ' ' << run.size << '\n';
    }
    output << '\n';
}

std::string_view sense_word(const Model &model)
{
    if (model.n_objectives() == 1 && model.objective(0).sense == ObjectiveSense::Maximize)
    {
        return "MAX";
    }
    return "MIN";
}

bool integral(VariableKind kind) noexcept
{
    return kind == VariableKind::Integer || kind == VariableKind::Binary;
}

auto scalar_terms(const Model &model, const Columns &columns, Index function)
{
    const auto scalar = [&columns](LinearTerm term) { return !in_matrix(columns, term.variable); };
    return model.linear_terms(function, function + 1) | std::views::filter(scalar);
}

std::size_t n_terms(const Model &model, const Columns &columns, const Row &row)
{
    if (row.function == kNone)
    {
        return 1;
    }
    return static_cast<std::size_t>(
        std::ranges::distance(scalar_terms(model, columns, row.function)));
}

std::vector<bool> used_functions(const Model &model)
{
    std::vector<bool> used(to_size(model.n_functions()), false);
    for (const Objective &objective : model.objectives(0, model.n_objectives()))
    {
        used[to_size(objective.function)] = true;
    }
    for (const Constraint &constraint : model.constraints(0, model.n_constraints()))
    {
        used[to_size(constraint.function)] = true;
    }
    for (const Index function : model.cone_functions(0, model.n_cones()))
    {
        used[to_size(function)] = true;
    }
    return used;
}

}

Plan::Plan(const Model &model)
    : model_(supported(model)), columns_(columns_of(model)), rows_(rows_of(model, columns_)),
      matrix_constraints_(matrix_constraints_of(model, columns_))
{
    assign_tables(model_, columns_.runs, tables_);
    assign_tables(model_, rows_.runs, tables_);
}

void Plan::print(std::ostream &output) const
{
    output << "VER\n3\n\n";
    print_tables(output, "POWCONES", tables_.powers);
    print_tables(output, "POW*CONES", tables_.duals);
    output << "OBJSENSE\n" << sense_word(model_) << "\n\n";
    print_matrix_variables(output, columns_.matrix_variables);
    print_runs(output, "VAR", columns_.runs);
    print_integers(output);
    print_matrix_constraints(output, model_, matrix_constraints_);
    print_runs(output, "CON", rows_.runs);
    print_objective_matrices(output, model_, columns_);
    print_objective(output);
    print_matrices(output, model_, columns_, rows_);
    print_terms(output);
    print_constants(output);
    print_matrix_terms(output, model_, matrix_constraints_);
    print_matrix_constants(output, model_, matrix_constraints_);
}

void Plan::report(Stream stream, const std::string &file) const
{
    for (const Variable &variable : model_.variables(0, model_.n_variables()))
    {
        if (variable.kind == VariableKind::Binary)
        {
            warn(stream, file, "CBF writes the binary variables as integers");
            break;
        }
    }
    if (named(model_))
    {
        warn(stream, file, "CBF leaves out the names");
    }
    const std::vector<bool> used = used_functions(model_);
    for (std::size_t function = 0; function < used.size(); ++function)
    {
        if (!used[function])
        {
            inform(stream,
                   file,
                   "CBF leaves out function " + text_of(function) + ", which no record uses");
        }
    }
}

void Plan::print_objective(std::ostream &output) const
{
    if (model_.n_objectives() == 0)
    {
        return;
    }
    const Index function = model_.objective(0).function;
    auto terms = scalar_terms(model_, columns_, function);
    if (!terms.empty())
    {
        output << "OBJACOORD\n" << std::ranges::distance(terms) << '\n';
        for (const LinearTerm &term : terms)
        {
            output << term.variable << ' ' << text_of(term.coefficient) << '\n';
        }
        output << '\n';
    }
    const Real constant = model_.constant(function);
    if (!identical(constant, 0.0))
    {
        output << "OBJBCOORD\n" << text_of(constant) << "\n\n";
    }
}

void Plan::print_integers(std::ostream &output) const
{
    std::vector<Index> integers;
    for (Index j = 0; j < model_.n_variables(); ++j)
    {
        if (integral(model_.variable(j).kind))
        {
            integers.push_back(j);
        }
    }
    if (integers.empty())
    {
        return;
    }
    output << "INT\n" << integers.size() << '\n';
    for (const Index j : integers)
    {
        output << j << '\n';
    }
    output << '\n';
}

void Plan::print_terms(std::ostream &output) const
{
    std::size_t total = 0;
    for (const Row &row : rows_.rows)
    {
        total += n_terms(model_, columns_, row);
    }
    if (total == 0)
    {
        return;
    }
    output << "ACOORD\n" << total << '\n';
    for (std::size_t i = 0; i < rows_.rows.size(); ++i)
    {
        const Row &row = rows_.rows[i];
        if (row.function == kNone)
        {
            output << i << ' ' << row.variable << " 1\n";
            continue;
        }
        for (const LinearTerm &term : scalar_terms(model_, columns_, row.function))
        {
            output << i << ' ' << term.variable << ' ' << text_of(term.coefficient) << '\n';
        }
    }
    output << '\n';
}

void Plan::print_constants(std::ostream &output) const
{
    std::vector<std::size_t> stated;
    for (std::size_t i = 0; i < rows_.rows.size(); ++i)
    {
        if (!identical(rows_.rows[i].constant, 0.0))
        {
            stated.push_back(i);
        }
    }
    if (stated.empty())
    {
        return;
    }
    output << "BCOORD\n" << stated.size() << '\n';
    for (const std::size_t i : stated)
    {
        output << i << ' ' << text_of(rows_.rows[i].constant) << '\n';
    }
    output << '\n';
}

}
