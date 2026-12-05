#include "ipm/utils/nonfinite.hpp"

#include "core/numbers.hpp"
#include "core/numeric/finite.hpp"
#include "core/text/text.hpp"
#include "ipm/form/form.hpp"
#include "ipm/form/iterate.hpp"

#include <cmath>
#include <cstddef>
#include <optional>
#include <string>

namespace biyos::ipm
{

using biyos::all_finite;

namespace
{

std::string row_message(Index row)
{
    return "row " + text_of(row) + " is not finite";
}

}

std::optional<std::string> nonfinite(const Form &form, const Values &values)
{
    if (!std::isfinite(values.objective) || !all_finite(values.gradient))
    {
        return "the objective is not finite";
    }
    const std::size_t row = first_nonfinite(values.rows);
    if (row < values.rows.size())
    {
        return row_message(to_index(row));
    }
    const std::size_t entry = first_nonfinite(values.jacobian);
    if (entry < values.jacobian.size())
    {
        return row_message(form.jacobian_pattern().rows()[entry]);
    }
    return std::nullopt;
}

bool all_finite(const Iterate &iterate) noexcept
{
    return all_finite(iterate.x) && all_finite(iterate.s) && all_finite(iterate.lambda) &&
           all_finite(iterate.w);
}

}
