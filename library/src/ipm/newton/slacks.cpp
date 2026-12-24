#include "ipm/newton/slacks.hpp"

#include "core/numbers.hpp"
#include "ipm/form/form.hpp"
#include "linalg/sparse/pattern.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <span>
#include <vector>

namespace biyos::ipm::newton
{

namespace
{

constexpr Real kCoupling = 1.0;

}

void Slacks::prepare(const Form &form, const linalg::Pattern &pattern)
{
    const Counts counts = form.counts();
    const std::size_t primal = to_size(counts.variables + counts.slacks);
    first_ = to_size(counts.variables);
    multipliers_.clear();
    for (const Index member : form.layout().rows.members)
    {
        multipliers_.push_back(primal + to_size(member));
    }
    gather(pattern);
    values_.assign(terms_.size(), 0.0);
    sums_.assign(multipliers_.size(), 0.0);
    steps_.assign(multipliers_.size(), 0.0);
}

void Slacks::gather(const linalg::Pattern &pattern)
{
    const std::size_t primal = first_ + multipliers_.size();
    terms_.clear();
    for (std::size_t j = 0; j < primal; ++j)
    {
        const std::size_t end = to_size(pattern.starts()[j + 1]);
        for (std::size_t slot = to_size(pattern.starts()[j]); slot < end; ++slot)
        {
            const std::size_t i = to_size(pattern.rows()[slot]);
            if (i < first_ || i >= primal)
            {
                continue;
            }
            terms_.push_back({.slack = i - first_, .column = j, .slot = slot});
            if (j >= first_ && i != j)
            {
                terms_.push_back({.slack = j - first_, .column = i, .slot = slot});
            }
        }
    }
}

void Slacks::load(std::span<const Real> matrix)
{
    std::ranges::fill(sums_, 0.0);
    for (std::size_t t = 0; t < terms_.size(); ++t)
    {
        values_[t] = matrix[terms_[t].slot];
        sums_[terms_[t].slack] += std::abs(values_[t]);
    }
}

void Slacks::recover(std::span<const Real> b, std::span<Real> y)
{
    std::ranges::copy(b.subspan(first_, steps_.size()), steps_.begin());
    for (std::size_t t = 0; t < terms_.size(); ++t)
    {
        steps_[terms_[t].slack] -= values_[t] * y[terms_[t].column];
    }
    for (std::size_t k = 0; k < steps_.size(); ++k)
    {
        if (sums_[k] < kCoupling)
        {
            y[multipliers_[k]] = steps_[k];
        }
    }
}

}
