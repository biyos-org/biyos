#include "simplex/enclosure.hpp"

#include "core/basis/status.hpp"
#include "core/numeric/finite.hpp"
#include "core/numeric/zero.hpp"
#include "core/timing/timer.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>

namespace biyos::simplex
{

namespace
{

using basis::Status;

Real raised(Real value) noexcept
{
    return is_zero(value) ? 0.0 : value + Tolerances::rounding(value, 0.0, 1);
}

Real gain_of(Sum sum, bool source) noexcept
{
    sum.add(source ? -1.0 : 0.0);
    return sum.reach();
}

bool open(const Bounds &bounds, std::size_t j) noexcept
{
    return !bounded(bounds.lower[j]) || !bounded(bounds.upper[j]);
}

}

Enclosure::Enclosure(const Form &form)
    : form_(form), entries_(form.bounds.lower.size()), variables_(form.constants.size(), 0),
      pinned_(variables_.size(), 0), queued_(pinned_), residual_(variables_.size(), 0.0),
      solution_(residual_), point_(form.objective.costs.size(), 0.0), gains_(entries_.size(), 0.0),
      largest_(gains_), sums_(entries_.size())
{
    queue_.reserve(variables_.size());
}

void Enclosure::weigh(const Basis &basis,
                      const Bounds &bounds,
                      std::span<const Real> y,
                      Index leaving)
{
    clear();
    unit_ = &Enclosure::transposed;
    for (std::size_t j = 0; j < entries_.size(); ++j)
    {
        entries_[j] = dot_column(form_.columns, to_index(j), y).audited();
    }
    const std::span<const Index> header = basis.header();
    for (std::size_t i = 0; i < header.size(); ++i)
    {
        variables_[i] = header[i];
        pinned_[i] = header[i] != leaving && open(bounds, to_size(header[i])) ? 1 : 0;
    }
}

void Enclosure::place(const Basis &basis, std::span<const Real> x)
{
    clear();
    unit_ = &Enclosure::forward;
    const std::size_t n = point_.size();
    for (std::size_t j = 0; j < n; ++j)
    {
        entries_[j] = {.value = x[j], .noise = 0.0};
    }
    for (std::size_t i = 0; i < variables_.size(); ++i)
    {
        const std::size_t logical = n + i;
        const bool basic = basis.statuses()[logical] == Status::Basic;
        entries_[logical] = dot_column(form_.rows, to_index(i), x.first(n)).audited();
        variables_[i] = to_index(logical);
        pinned_[i] = !basic && is_zero(x[logical]) ? 1 : 0;
    }
}

void Enclosure::pin()
{
    for (std::size_t i = 0; i < pinned_.size(); ++i)
    {
        if (pinned_[i] != 0)
        {
            Noisy &entry = entries_[to_size(variables_[i])];
            residual_[i] = std::abs(entry.value) + entry.noise;
            entry = {};
            if (!is_zero(residual_[i]))
            {
                enqueue(i);
            }
        }
    }
}

Next Enclosure::close(Run &run)
{
    const Timer timer(run.timing.stream, run.timing.tree, "simplex", "proof");
    for (std::size_t next = 0; next < queue_.size(); ++next)
    {
        const Index source = queue_[next];
        const Next answer = (this->*unit_)(run, source);
        if (answer != Next::Continue || run.deadline.reached())
        {
            return answer;
        }
        const Real total = spread();
        if (!(total < 1.0))
        {
            return Next::Continue;
        }
        gather(residual_[to_size(source)], total);
    }
    finish();
    return Next::Continue;
}

bool Enclosure::known() const noexcept
{
    return known_;
}

std::span<const Noisy> Enclosure::entries() const noexcept
{
    return entries_;
}

void Enclosure::clear() noexcept
{
    std::ranges::fill(queued_, std::uint8_t{0});
    std::ranges::fill(largest_, 0.0);
    std::ranges::fill(sums_, Sum{});
    queue_.clear();
    carry_ = {};
    radius_ = 0.0;
    known_ = false;
}

Next Enclosure::transposed(Run &run, Index source)
{
    std::ranges::fill(solution_, 0.0);
    solution_[to_size(source)] = 1.0;
    const Next next = run.factor.solve_transposed(solution_);
    if (next != Next::Continue)
    {
        return next;
    }
    const Index target = variables_[to_size(source)];
    for (std::size_t j = 0; j < gains_.size(); ++j)
    {
        const Index variable = to_index(j);
        gains_[j] = gain_of(dot_column(form_.columns, variable, solution_), variable == target);
    }
    return next;
}

Next Enclosure::forward(Run &run, Index source)
{
    std::ranges::fill(solution_, 0.0);
    solution_[to_size(source)] = 1.0;
    const Next next = run.factor.solve(solution_);
    if (next != Next::Continue)
    {
        return next;
    }
    const std::size_t n = point_.size();
    const std::span<const Index> header = run.basis.header();
    std::ranges::fill(point_, 0.0);
    for (std::size_t i = 0; i < header.size(); ++i)
    {
        if (to_size(header[i]) < n)
        {
            point_[to_size(header[i])] = solution_[i];
        }
    }
    std::ranges::transform(point_, gains_.begin(), [](Real value) { return std::abs(value); });
    for (std::size_t i = 0; i < solution_.size(); ++i)
    {
        const Index row = to_index(i);
        gains_[n + i] = gain_of(dot_column(form_.rows, row, point_), row == source);
    }
    return next;
}

Real Enclosure::spread()
{
    Sum total;
    for (std::size_t i = 0; i < pinned_.size(); ++i)
    {
        Real &gain = gains_[to_size(variables_[i])];
        if (pinned_[i] != 0 && !is_zero(gain))
        {
            total.add(gain);
            enqueue(i);
            gain = 0.0;
        }
    }
    return total.reach();
}

void Enclosure::enqueue(std::size_t unit)
{
    if (queued_[unit] == 0)
    {
        queued_[unit] = 1;
        queue_.push_back(to_index(unit));
    }
}

void Enclosure::gather(Real weight, Real total) noexcept
{
    radius_ = (std::max)(radius_, total);
    carry_.add_product(weight, total);
    for (std::size_t j = 0; j < gains_.size(); ++j)
    {
        sums_[j].add_product(weight, gains_[j]);
        largest_[j] = (std::max)(largest_[j], gains_[j]);
    }
}

void Enclosure::finish() noexcept
{
    const Real excess = raised(carry_.reach() / (1.0 - radius_));
    known_ = true;
    for (std::size_t j = 0; j < entries_.size(); ++j)
    {
        Sum sum = sums_[j];
        sum.add_product(excess, largest_[j]);
        entries_[j].noise = raised(entries_[j].noise + raised(sum.reach()));
        known_ = known_ && std::isfinite(entries_[j].noise);
    }
}

}
