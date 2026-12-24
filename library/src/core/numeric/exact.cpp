#include "core/numeric/exact.hpp"

#include "core/numbers.hpp"
#include "core/numeric/finite.hpp"
#include "core/numeric/zero.hpp"

#include <cstddef>

namespace biyos
{

void ExactSum::add(Real value)
{
    std::size_t kept = 0;
    for (const Real part : parts_)
    {
        const Real error = sum_error(value, part);
        value += part;
        if (!is_zero(error))
        {
            parts_[kept++] = error;
        }
    }
    parts_.resize(kept);
    if (!is_zero(value))
    {
        parts_.push_back(value);
    }
}

void ExactSum::add_product(Real a, Real b)
{
    add(product_error(a, b));
    add(a * b);
}

void ExactSum::add_product(Real a, Real b, Real c)
{
    add_product(a, product_error(b, c));
    add_product(a, b * c);
}

bool ExactSum::known() const noexcept
{
    return all_finite(parts_);
}

int ExactSum::sign() const noexcept
{
    if (parts_.empty())
    {
        return 0;
    }
    return parts_.back() > 0.0 ? 1 : -1;
}

}
