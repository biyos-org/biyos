#include "io/nl/sol/sol.hpp"

#include "core/env/error.hpp"
#include "core/env/status.hpp"
#include "core/env/version.hpp"
#include "core/numbers.hpp"
#include "core/options/text.hpp"
#include "core/text/text.hpp"
#include "io/nl/header.hpp"
#include "io/nl/sol/codes.hpp"
#include "io/nl/writer/layout.hpp"
#include "io/nl/writer/usage.hpp"
#include "io/utils/refuse.hpp"
#include "model/model.hpp"

#include <cmath>
#include <cstddef>
#include <optional>
#include <ostream>
#include <span>
#include <string>
#include <vector>

namespace biyos::nl
{

namespace
{

void check_fit(const Model &model, const Solution &solution)
{
    const bool fits = to_index(solution.x.size()) == model.n_variables() &&
                      to_index(solution.rows.size()) == model.n_constraints();
    if (!fits)
    {
        throw Error(ErrorKind::InvalidArgument, "result", "does not fit the model");
    }
}

std::vector<Index> algebraic_of(const Records &records)
{
    const std::size_t n = records.rows.size() - to_size(records.logical_rows);
    std::vector<Index> rows;
    for (const Row &row : std::span(records.rows).first(n))
    {
        rows.push_back(row.record);
    }
    return rows;
}

std::vector<Offset> options_of(const Model &model)
{
    if (const NlFile *file = model.nl_file())
    {
        return file->options;
    }
    return {kOptions.begin(), kOptions.end()};
}

std::optional<Real> vbtol_of(const Model &model)
{
    const NlFile *file = model.nl_file();
    return file ? file->vbtol : std::nullopt;
}

std::string number_of(Real value)
{
    if (std::isnan(value))
    {
        return "NaN";
    }
    if (std::isinf(value))
    {
        return std::signbit(value) ? "-Infinity" : "Infinity";
    }
    return text_of(value);
}

std::string message_of(const Model &model, const Solution &solution)
{
    std::string message = "biyos " + dotted(version()) + ": ";
    message += name_of(solution.termination);
    message += "; claim ";
    message += name_of(solution.claim);
    if (model.n_objectives() > 0)
    {
        message += "; objective " + number_of(solution.objective);
    }
    return message;
}

void print_values(std::ostream &output, std::span<const Real> values)
{
    for (const Real value : values)
    {
        output << number_of(value) << '\n';
    }
}

void print_counts(std::ostream &output, std::size_t duals, std::size_t primals)
{
    output << duals << '\n' << duals << '\n' << primals << '\n' << primals << '\n';
}

}

Real dual_sign(const Model &model) noexcept
{
    if (model.n_objectives() == 0)
    {
        return 1.0;
    }
    return model.objective(0).sense == ObjectiveSense::Maximize ? -1.0 : 1.0;
}

Sol::Sol(const Model &model, const Solution &solution)
    : message_(message_of(model, solution)), options_(options_of(model)), vbtol_(vbtol_of(model)),
      code_(code_of(solution.termination))
{
    check_fit(model, solution);
    check_absent("an AMPL solution file", model, Family::Complement, "complementarity constraints");
    const Records records = records_of(model);
    const Usage usage(model, records.rows);
    const Columns columns = columns_of(model, usage);
    const NlFile *file = model.nl_file();
    const std::vector<Index> algebraic = algebraic_of(records);
    const std::span<const Index> rows = file ? file->rows : algebraic;
    const std::span<const Index> order = file ? file->columns : columns.order;
    const Real sense = dual_sign(model);
    for (const Index row : rows)
    {
        duals_.push_back(sense * solution.rows[to_size(row)]);
    }
    for (const Index variable : order)
    {
        primals_.push_back(solution.x[to_size(variable)]);
    }
}

void Sol::print(std::ostream &output) const
{
    output << message_ << "\n\n";
    if (!options_.empty())
    {
        output << "Options\n" << options_.size() + (vbtol_ ? 2 : 0) << '\n';
        for (const Offset option : options_)
        {
            output << option << '\n';
        }
        print_counts(output, duals_.size(), primals_.size());
    }
    if (vbtol_)
    {
        output << number_of(*vbtol_) << '\n';
    }
    print_values(output, duals_);
    print_values(output, primals_);
    output << "objno 0 " << code_ << '\n';
}

}
