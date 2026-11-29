#include "linalg/dense/inertia.hpp"

#include "core/env/error.hpp"
#include "core/numbers.hpp"
#include "core/numeric/zero.hpp"
#include "core/text/text.hpp"
#include "linalg/dense/ldl.hpp"
#include "linalg/sparse/block.hpp"

#include <algorithm>
#include <cmath>
#include <string>

namespace biyos::linalg
{

namespace
{

struct Pair
{
    Real large;
    Real small;
};

int exponent_of(Real value)
{
    int exponent = 0;
    std::frexp(value, &exponent);
    return exponent;
}

Pair eigenvalues(Real a, Real b, Real c)
{
    const Real largest = (std::max)({std::abs(a), std::abs(b), std::abs(c)});
    if (is_zero(largest))
    {
        return {.large = 0.0, .small = 0.0};
    }
    const int shift = exponent_of(largest);
    const Real x = std::scalbn(a, -shift);
    const Real y = std::scalbn(b, -shift);
    const Real z = std::scalbn(c, -shift);
    const Real middle = (x + z) / 2.0;
    const Real radius = std::hypot((x - z) / 2.0, y);
    const Real large = middle + std::copysign(radius, middle);
    const Real small = (x * z - y * y) / large;
    return {.large = std::scalbn(large, shift), .small = std::scalbn(small, shift)};
}

void count(Inertia &inertia, Real value, Real threshold)
{
    if (value > threshold)
    {
        ++inertia.positive;
    }
    else if (value < -threshold)
    {
        ++inertia.negative;
    }
    else
    {
        ++inertia.zero;
    }
}

void check_threshold(Real threshold)
{
    if (!(threshold >= 0.0))
    {
        const std::string reason =
            "threshold " + text_of(threshold) + " is not a nonnegative number";
        throw Error(ErrorKind::InvalidArgument, "inertia", reason);
    }
}

Index read_pivot(Inertia &inertia, const Ldl &ldl, Index k, Real threshold)
{
    const Block &d = ldl.factors;
    if (ldl.pivots[to_size(k)] > 0)
    {
        count(inertia, d.at(k, k), threshold);
        return 1;
    }
    const Pair pair = eigenvalues(d.at(k, k), ldl.subdiagonal[to_size(k)], d.at(k + 1, k + 1));
    count(inertia, pair.large, threshold);
    count(inertia, pair.small, threshold);
    return 2;
}

}

Inertia inertia_of(const Ldl &ldl, Real threshold)
{
    check_threshold(threshold);
    Inertia inertia{.positive = 0, .negative = 0, .zero = 0};
    Index k = 0;
    while (k < ldl.factors.rows())
    {
        k += read_pivot(inertia, ldl, k, threshold);
    }
    return inertia;
}

}
