#include "linalg/lu/source.hpp"

#include "core/numeric/finite.hpp"
#include "core/text/text.hpp"
#include "linalg/sparse/partner.hpp"

#include <string>

namespace biyos::linalg
{

namespace
{

[[noreturn]] void refuse_column(Index j, const std::string &reason)
{
    refuse("column " + text_of(j), reason);
}

void check_column(const Source &source, Index j, lu::Marks &marks)
{
    const std::span<const Index> rows = source.columns.column(j);
    const std::span<const Real> values = column_values(source, j);
    if (!all_finite(values))
    {
        refuse_column(j, "entry " + text_of(first_nonfinite(values)) + " is not finite");
    }
    lu::next(marks);
    for (const Index i : rows)
    {
        if (lu::repeated(marks, i))
        {
            refuse_column(j, lu::repeat_text(i));
        }
    }
}

void check_chosen(const Source &source, std::span<const Index> chosen, lu::Marks &marks)
{
    const Index width = source.columns.width();
    const Index height = source.columns.height();
    for (const Index j : chosen)
    {
        if (j < 0 || j >= width + height)
        {
            refuse("chosen", "index " + text_of(j) + " is out of range");
        }
        if (j < width)
        {
            check_column(source, j, marks);
        }
    }
}

}

Real value_of(Logical logical) noexcept
{
    switch (logical)
    {
    case Logical::Unit:
        return 1.0;
    case Logical::Negated:
        return -1.0;
    }
    return 0.0;
}

std::span<const Real> column_values(const Source &source, Index j) noexcept
{
    const Offset first = source.columns.starts()[to_size(j)];
    return source.values.subspan(to_size(first), source.columns.column(j).size());
}

void check_source(const Source &source, std::span<const Index> chosen, Real u, lu::Marks &marks)
{
    const Index height = source.columns.height();
    if (!(u > 0.0 && u <= 1.0))
    {
        refuse("pivot threshold", text_of(u) + " is outside (0, 1]");
    }
    if (source.values.size() != to_size(source.columns.entries()))
    {
        refuse("values",
               text_of(source.values.size()) + " for " + text_of(source.columns.entries()) +
                   " entries");
    }
    if (chosen.size() != to_size(height))
    {
        refuse("chosen", text_of(chosen.size()) + " columns for height " + text_of(height));
    }
    lu::reset(marks, height);
    check_chosen(source, chosen, marks);
}

}
