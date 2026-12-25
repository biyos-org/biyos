#include "relax/envelopes/extremes.hpp"

#include "core/numbers.hpp"
#include "core/numeric/finite.hpp"
#include "core/numeric/identical.hpp"
#include "core/numeric/limits.hpp"
#include "expr/analysis/intervals/interval.hpp"
#include "relax/envelopes/row.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <span>

namespace biyos::relax
{

namespace
{

class Operands
{
  public:
    explicit Operands(std::span<const Interval> children) noexcept : children_(children) {}

    Operands negation() const noexcept
    {
        Operands other = *this;
        other.negated_ = !negated_;
        return other;
    }

    std::size_t size() const noexcept { return children_.size(); }

    bool is_negated() const noexcept { return negated_; }

    Interval operator[](std::size_t k) const noexcept
    {
        return negated_ ? -children_[k] : children_[k];
    }

  private:
    std::span<const Interval> children_;
    bool negated_ = false;
};

Real largest_lower(const Operands &operands) noexcept
{
    Real largest = -kInfinity;
    for (std::size_t k = 0; k < operands.size(); ++k)
    {
        largest = (std::max)(largest, operands[k].lower());
    }
    return largest;
}

Real second_upper(const Operands &operands) noexcept
{
    Real largest = -kInfinity;
    Real second = -kInfinity;
    for (std::size_t k = 0; k < operands.size(); ++k)
    {
        const Real upper = operands[k].upper();
        second = (std::max)(second, (std::min)(largest, upper));
        largest = (std::max)(largest, upper);
    }
    return second;
}

Real chord_slope(Interval operand, Real level) noexcept
{
    const Real lower = operand.lower();
    const Real upper = operand.upper();
    if (upper <= level || !bounded(lower))
    {
        return 0.0;
    }
    return bounded(upper) ? std::fmin((upper - level) / (upper - lower), 1.0) : 1.0;
}

Interval kept_part(Real coefficient) noexcept
{
    const bool none = identical(coefficient, -1.0);
    return none ? Interval::point(0.0) : Interval::point(1.0) + Interval::point(coefficient);
}

Real height_of(const Operands &operands, std::span<const Real> coefficients) noexcept
{
    Interval height = Interval::empty();
    Interval others = Interval::point(0.0);
    for (std::size_t k = 0; k < operands.size(); ++k)
    {
        const Interval operand = operands[k];
        const Interval term = Interval::point(coefficients[k]) * operand;
        height = hull(height + term, kept_part(coefficients[k]) * operand + others);
        others = others + term;
    }
    return height.upper();
}

void clear(Row<> &row) noexcept
{
    std::ranges::fill(row.coefficients, 0.0);
    row.lower = -kInfinity;
    row.upper = kInfinity;
}

void set_chord(const Operands &operands, Real level, Row<> &row) noexcept
{
    clear(row);
    for (std::size_t k = 0; k < operands.size(); ++k)
    {
        row.coefficients[k] = -chord_slope(operands[k], level);
    }
    const Real height = height_of(operands, row.coefficients);
    if (!std::isfinite(height))
    {
        clear(row);
        return;
    }
    if (operands.is_negated())
    {
        row.lower = -height;
        return;
    }
    row.upper = height;
}

void set_chords(const Operands &operands, std::span<Row<>, 2> rows) noexcept
{
    const Real first = largest_lower(operands);
    const Real second = second_upper(operands);
    set_chord(operands, first, rows[0]);
    if (second > first)
    {
        set_chord(operands, second, rows[1]);
        return;
    }
    clear(rows[1]);
}

void set_supports(const Operands &operands, std::span<Row<1>> rows) noexcept
{
    const Real largest = largest_lower(operands);
    const Row<1> support = operands.is_negated() ? Row<1>{.coefficients = {-1.0}, .upper = 0.0}
                                                 : Row<1>{.coefficients = {-1.0}, .lower = 0.0};
    for (std::size_t k = 0; k < rows.size(); ++k)
    {
        const bool reached = largest < kInfinity && operands[k].upper() >= largest;
        rows[k] = reached ? support : Row<1>{};
    }
}

}

void max_below(std::span<const Interval> children, std::span<Row<1>> rows) noexcept
{
    set_supports(Operands(children), rows);
}

void max_above(std::span<const Interval> children, std::span<Row<>, 2> rows) noexcept
{
    set_chords(Operands(children), rows);
}

void min_below(std::span<const Interval> children, std::span<Row<>, 2> rows) noexcept
{
    set_chords(Operands(children).negation(), rows);
}

void min_above(std::span<const Interval> children, std::span<Row<1>> rows) noexcept
{
    set_supports(Operands(children).negation(), rows);
}

}
