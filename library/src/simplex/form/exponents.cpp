#include "simplex/form/exponents.hpp"

#include "core/numbers.hpp"
#include "simplex/form/balance.hpp"
#include "simplex/form/form.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdlib>
#include <limits>
#include <optional>
#include <span>
#include <vector>

namespace biyos::simplex
{

namespace
{

constexpr int kLowest = std::numeric_limits<Real>::min_exponent - 1;
constexpr int kHighest = std::numeric_limits<Real>::max_exponent - 1;
constexpr auto kFar = static_cast<Real>((std::numeric_limits<int>::max)() / 4);

struct Window
{
    int low = (std::numeric_limits<int>::min)();
    int high = (std::numeric_limits<int>::max)();
};

std::optional<int> log_of(Real value) noexcept
{
    const int kind = std::fpclassify(value);
    if (kind == FP_NORMAL || kind == FP_SUBNORMAL)
    {
        return std::ilogb(value);
    }
    return std::nullopt;
}

void admit(Window &window, std::optional<int> log, int sign) noexcept
{
    if (!log)
    {
        return;
    }
    const int low = sign > 0 ? kLowest - *log : *log - kHighest;
    const int high = sign > 0 ? kHighest - *log : *log - kLowest;
    window.low = (std::max)(window.low, low);
    window.high = (std::min)(window.high, high);
}

void admit_own(Window &window, const Bounds &bounds, std::size_t k) noexcept
{
    admit(window, log_of(bounds.lower[k]), 1);
    admit(window, log_of(bounds.upper[k]), 1);
    admit(window, log_of(bounds.allowances.lower[k]), 1);
    admit(window, log_of(bounds.allowances.upper[k]), 1);
}

Window window_of(const Matrix &matrix, std::size_t k, std::span<const int> inner, int sign) noexcept
{
    const std::span<const Offset> starts = matrix.pattern.starts();
    const std::span<const Index> indices = matrix.pattern.rows();
    Window window;
    for (auto p = to_size(starts[k]); p < to_size(starts[k + 1]); ++p)
    {
        const std::optional<int> log = log_of(matrix.values[p]);
        if (log)
        {
            admit(window, *log - sign * inner[to_size(indices[p])], sign);
        }
    }
    return window;
}

Real mean_of(const Matrix &matrix, std::size_t k, std::span<const int> inner) noexcept
{
    const std::span<const Offset> starts = matrix.pattern.starts();
    const std::span<const Index> indices = matrix.pattern.rows();
    Real sum = 0.0;
    Offset count = 0;
    for (auto p = to_size(starts[k]); p < to_size(starts[k + 1]); ++p)
    {
        const Real value = matrix.values[p];
        if (log_of(value))
        {
            sum += std::log2(std::abs(value)) + static_cast<Real>(inner[to_size(indices[p])]);
            ++count;
        }
    }
    return count == 0 ? 0.0 : sum / static_cast<Real>(count);
}

int nearest(Real target, Window window) noexcept
{
    if (window.low > window.high)
    {
        return 0;
    }
    const auto wanted = static_cast<int>(std::round(std::clamp(target, -kFar, kFar)));
    const int kept = std::clamp(wanted, window.low, window.high);
    const bool apart = window.low > 0 || window.high < 0;
    return apart && std::abs(wanted) <= std::abs(kept - wanted) ? 0 : kept;
}

void place_rows(const Form &form, std::span<const Real> targets, std::span<int> exponents) noexcept
{
    const auto n = to_size(form.n());
    for (std::size_t i = 0; i < to_size(form.m()); ++i)
    {
        Window window = window_of(form.rows, i, exponents.first(n), 1);
        admit_own(window, form.bounds, n + i);
        admit(window, log_of(form.constants[i]), 1);
        exponents[n + i] = nearest(targets[n + i], window);
    }
}

void place_columns(const Form &form, std::span<int> exponents) noexcept
{
    const auto n = to_size(form.n());
    const std::span<const int> rows = exponents.subspan(n);
    for (std::size_t j = 0; j < n; ++j)
    {
        Window window = window_of(form.columns, j, rows, -1);
        admit_own(window, form.bounds, j);
        admit(window, log_of(form.objective.costs[j]), -1);
        exponents[j] = nearest(mean_of(form.columns, j, rows), window);
    }
}

}

std::vector<int> exponents_of(const Form &form)
{
    const std::vector<Real> targets = balance(form);
    std::vector<int> exponents(targets.size(), 0);
    place_rows(form, targets, exponents);
    place_columns(form, exponents);
    return exponents;
}

}
