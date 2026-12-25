#include "relax/extended/update.hpp"

#include "core/env/error.hpp"
#include "core/numbers.hpp"
#include "core/numeric/limits.hpp"
#include "expr/analysis/intervals/interval.hpp"
#include "expr/forms/terms.hpp"
#include "model/model.hpp"
#include "model/utils/checks.hpp"
#include "relax/envelopes/product.hpp"
#include "relax/envelopes/row.hpp"
#include "relax/envelopes/square.hpp"
#include "relax/extended/columns.hpp"
#include "relax/extended/layout.hpp"

#include <cstddef>
#include <numeric>
#include <span>
#include <string>
#include <variant>
#include <vector>

namespace biyos::relax
{

namespace
{

Interval enclosure(const Pair &pair, std::span<const Interval> boxes) noexcept
{
    const Interval row = boxes[to_size(pair.row)];
    const Interval column = boxes[to_size(pair.column)];
    return pair.row == pair.column ? abs(row) * abs(row) : row * column;
}

Interval enclosure(const Form &form, std::span<const Interval> boxes) noexcept
{
    Interval sum = Interval::point(form.constant);
    for (const LinearTerm &term : form.terms)
    {
        sum = sum + Interval::point(term.coefficient) * boxes[to_size(term.variable)];
    }
    return sum;
}

std::size_t moving_rows(std::span<const Product> products) noexcept
{
    std::size_t total = 0;
    for (const Product &product : products)
    {
        const Index fixed = block_of(product).curve == kNoRow ? 0 : 1;
        total += to_size(rows_of(product) - fixed);
    }
    return total;
}

void check_size(std::span<const Real> bounds, Index users)
{
    if (bounds.size() != to_size(users))
    {
        throw Error(ErrorKind::InvalidArgument, "box", "not one bound per variable");
    }
}

}

Updater::Updater(const Layout &layout)
    : boxes_(to_size(layout.columns.size()), Interval::entire()), columns_(boxes_.size()),
      variables_(boxes_.size(), widest(VariableKind::Continuous))
{
    std::iota(columns_.begin(), columns_.end(), Index{0});
    const std::size_t rows = moving_rows(layout.products);
    rows_.reserve(rows);
    records_.reserve(rows);
    terms_.reserve(2 * rows);
    coefficients_.reserve(2 * rows);
}

void Updater::apply(const Layout &layout,
                    std::span<const Real> lower,
                    std::span<const Real> upper,
                    Model &model)
{
    check_size(lower, layout.columns.users());
    check_size(upper, layout.columns.users());
    read(lower, upper);
    bound(layout.columns);
    bend(layout.products, model);
    write(model);
}

void Updater::read(std::span<const Real> lower, std::span<const Real> upper)
{
    for (std::size_t j = 0; j < lower.size(); ++j)
    {
        boxes_[j] = Interval(lower[j], upper[j]);
        if (boxes_[j].is_empty())
        {
            const std::string object = item(noun_of(Family::Variable), to_index(j));
            throw Error(ErrorKind::InvalidArgument, object, "the box holds no value");
        }
    }
}

void Updater::bound(const Columns &columns)
{
    const auto enclosed = [&](const auto &definition) { return enclosure(definition, boxes_); };
    for (Index column = columns.users(); column < columns.size(); ++column)
    {
        boxes_[to_size(column)] = std::visit(enclosed, columns.definition(column));
    }
    for (std::size_t j = 0; j < boxes_.size(); ++j)
    {
        variables_[j].lower = boxes_[j].lower();
        variables_[j].upper = boxes_[j].upper();
    }
}

template <std::size_t Factors>
void Updater::add(Index row, const Row<Factors> &envelope, const Slots &slots, const Model &model)
{
    rows_.push_back(row);
    records_.push_back({.function = row, .lower = envelope.lower, .upper = envelope.upper});
    const Offset first = to_offset(model.linear_terms(0, row).size());
    for (std::size_t k = 0; k < Factors; ++k)
    {
        terms_.push_back(first + slots.factors[k]);
        coefficients_.push_back(envelope.coefficients[k]);
    }
}

void Updater::bend(std::span<const Product> products, const Model &model)
{
    rows_.clear();
    records_.clear();
    terms_.clear();
    coefficients_.clear();
    for (const Product &product : products)
    {
        const Block block = block_of(product);
        const Interval x = boxes_[to_size(product.row)];
        if (is_square(product))
        {
            if (product.sides.upper)
            {
                add(block.secant, square_secant(x), block.slots, model);
            }
            continue;
        }
        const ProductEnvelope envelope = product_envelope(x, boxes_[to_size(product.column)]);
        if (product.sides.lower)
        {
            add(block.below[0], envelope.below[0], block.slots, model);
            add(block.below[1], envelope.below[1], block.slots, model);
        }
        if (product.sides.upper)
        {
            add(block.above[0], envelope.above[0], block.slots, model);
            add(block.above[1], envelope.above[1], block.slots, model);
        }
    }
}

void Updater::write(Model &model) const
{
    model.set_variables(columns_, variables_);
    model.set_linear_coefficients(terms_, coefficients_);
    model.set_constraints(rows_, records_);
}

}
