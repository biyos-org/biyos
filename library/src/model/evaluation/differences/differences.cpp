#include "model/evaluation/differences/differences.hpp"

#include "core/numbers.hpp"
#include "core/options/options.hpp"
#include "model/evaluation/callbacks.hpp"
#include "model/evaluation/differences/groups.hpp"
#include "model/evaluation/differences/patterns.hpp"
#include "model/evaluation/differences/steps.hpp"
#include "model/expressions/callbacks.hpp"
#include "model/model.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <limits>
#include <span>
#include <vector>

namespace biyos::differences
{

using evaluation::Part;
using evaluation::sample;

namespace
{

struct Samples
{
    std::span<Real> base;
    std::span<Real> first;
    std::span<Real> second;
};

std::size_t width_of(const Model &model, const Callback &callback) noexcept
{
    return callback.dense ? to_size(model.n_variables()) : callback.variables.size();
}

Samples samples_of(Workspace &work, std::size_t width) noexcept
{
    return {.base = std::span(work.base).first(width),
            .first = std::span(work.first).first(width),
            .second = std::span(work.second).first(width)};
}

Request moved(const Request &request, std::span<const Real> point) noexcept
{
    return {.session = request.session,
            .callback = request.callback,
            .thread = request.thread,
            .x = point,
            .w = {},
            .v = {}};
}

bool values(const Input &input, std::span<const Real> point, std::span<Real> into)
{
    return sample(input.checker, input.callback, Part::Function, moved(input.request, point), into);
}

bool gradients(const Input &input,
               const Plan &plan,
               std::span<Real> raw,
               std::span<const Real> point,
               std::span<Real> into)
{
    if (!sample(input.checker, input.callback, Part::Jacobian, moved(input.request, point), raw))
    {
        return false;
    }
    std::ranges::fill(into, 0.0);
    const std::span<const Real> w = input.request.w;
    for (std::size_t p = 0; p < raw.size(); ++p)
    {
        const IndexPair &pair = plan.gradient[p];
        into[to_size(pair.column)] += w[to_size(pair.row)] * raw[p];
    }
    return true;
}

struct Values
{
    const Input &input;

    bool operator()(std::span<const Real> point, std::span<Real> into) const
    {
        return values(input, point, into);
    }
};

struct Gradients
{
    const Input &input;
    const Plan &plan;
    std::span<Real> raw;

    bool operator()(std::span<const Real> point, std::span<Real> into) const
    {
        return gradients(input, plan, raw, point, into);
    }
};

void undefined(std::span<Real> out) noexcept
{
    std::ranges::fill(out, std::numeric_limits<Real>::quiet_NaN());
}

bool central(const Step &step) noexcept
{
    return step.form == Form::Central;
}

bool based(const Scheme &scheme, std::span<const Step> steps) noexcept
{
    return scheme.differences == Differences::Forward || !std::ranges::all_of(steps, central);
}

bool finite(const Step &step) noexcept
{
    return std::isfinite(step.first) && std::isfinite(step.second);
}

bool nonzero(Real value) noexcept
{
    return value < 0.0 || value > 0.0;
}

template <typename Source>
bool shifted(const Group &group,
             std::span<const Step> steps,
             Real Step::*offset,
             std::span<const Real> x,
             std::span<Real> point,
             const Source &source,
             std::span<Real> into)
{
    for (const Index j : group.columns)
    {
        point[to_size(j)] = x[to_size(j)] + steps[to_size(j)].*offset;
    }
    const bool defined = source(point, into);
    for (const Index j : group.columns)
    {
        point[to_size(j)] = x[to_size(j)];
    }
    return defined;
}

void read(const Group &group,
          std::span<const Step> steps,
          const Samples &samples,
          std::span<Real> out) noexcept
{
    for (const Read &entry : group.reads)
    {
        const auto row = to_size(entry.row);
        out[to_size(entry.entry)] = combine(steps[to_size(entry.column)],
                                            samples.base[row],
                                            samples.first[row],
                                            samples.second[row]);
    }
}

template <typename Source>
bool grouped(const Input &input,
             const Grouping &grouping,
             const Source &source,
             Workspace &work,
             const Samples &samples,
             std::span<Real> out)
{
    const std::span<const Real> x = input.request.x;
    const std::span<Step> steps = std::span(work.steps).first(x.size());
    steps_of(input.scheme, x, input.bounds, steps);
    const std::span<Real> point = std::span(work.point).first(x.size());
    std::ranges::copy(x, point.begin());
    if (based(input.scheme, steps) && !source(x, samples.base))
    {
        return false;
    }
    const bool twice = input.scheme.differences == Differences::Central;
    for (const Group &group : grouping.groups)
    {
        if (!shifted(group, steps, &Step::first, x, point, source, samples.first) ||
            (twice && !shifted(group, steps, &Step::second, x, point, source, samples.second)))
        {
            return false;
        }
        read(group, steps, samples, out);
    }
    return true;
}

void along(std::span<const Real> x, std::span<const Real> v, Real t, std::span<Real> point) noexcept
{
    for (std::size_t i = 0; i < x.size(); ++i)
    {
        point[i] = x[i] + t * v[i];
    }
}

template <typename Source>
bool directional(const Input &input, const Source &source, Workspace &work, std::span<Real> out)
{
    const std::span<const Real> x = input.request.x;
    const std::span<const Real> v = input.request.v;
    const Step step = step_along(input.scheme, x, v, input.bounds);
    if (!finite(step))
    {
        return false;
    }
    const Samples samples = samples_of(work, x.size());
    const std::span<Real> point = std::span(work.point).first(x.size());
    if (step.form != Form::Central && !source(x, samples.base))
    {
        return false;
    }
    along(x, v, step.first, point);
    if (!source(point, samples.first))
    {
        return false;
    }
    if (step.form != Form::Forward)
    {
        along(x, v, step.second, point);
        if (!source(point, samples.second))
        {
            return false;
        }
    }
    for (std::size_t i = 0; i < out.size(); ++i)
    {
        out[i] = combine(step, samples.base[i], samples.first[i], samples.second[i]);
    }
    return true;
}

}

Workspace::Workspace(const Sizes &sizes)
    : point(sizes.inputs), steps(sizes.inputs), lower(sizes.inputs), upper(sizes.inputs),
      raw(sizes.entries), base(sizes.outputs), first(sizes.outputs), second(sizes.outputs)
{
}

Sizes sizes_of(const Model &model, std::span<const Plan> plans)
{
    Sizes sizes{.inputs = 0, .outputs = 0, .entries = 0};
    for (Index c = 0; c < model.n_callbacks(); ++c)
    {
        const Callback &callback = model.callback(c);
        const Plan &plan = plans[to_size(c)];
        const std::size_t width = width_of(model, callback);
        if (plan.jacobian)
        {
            sizes.inputs = (std::max)(sizes.inputs, width);
            sizes.outputs = (std::max)(sizes.outputs, callback.covered.size());
        }
        if (plan.hessian || plan.product)
        {
            sizes.inputs = (std::max)(sizes.inputs, width);
            sizes.outputs = (std::max)(sizes.outputs, width);
            sizes.entries = (std::max)(sizes.entries, plan.gradient.size());
        }
    }
    return sizes;
}

Bounds bounds_of(const Model &model, const Callback &callback, Workspace &work)
{
    const std::size_t width = width_of(model, callback);
    for (std::size_t j = 0; j < width; ++j)
    {
        const Index index = callback.dense ? to_index(j) : callback.variables[j];
        const Variable &variable = model.variable(index);
        work.lower[j] = variable.lower;
        work.upper[j] = variable.upper;
    }
    return {.lower = std::span(work.lower).first(width),
            .upper = std::span(work.upper).first(width)};
}

void jacobian(const Input &input, const Plan &plan, Workspace &work, std::span<Real> out)
{
    const Values source{.input = input};
    const Samples samples = samples_of(work, input.callback.covered.size());
    if (!grouped(input, *plan.jacobian, source, work, samples, out))
    {
        undefined(out);
    }
}

void hessian(const Input &input, const Plan &plan, Workspace &work, std::span<Real> out)
{
    const Gradients source{.input = input,
                           .plan = plan,
                           .raw = std::span(work.raw).first(plan.gradient.size())};
    const Samples samples = samples_of(work, input.request.x.size());
    if (!grouped(input, *plan.hessian, source, work, samples, out))
    {
        undefined(out);
    }
}

void product(const Input &input, const Plan &plan, Workspace &work, std::span<Real> out)
{
    const Gradients source{.input = input,
                           .plan = plan,
                           .raw = std::span(work.raw).first(plan.gradient.size())};
    std::ranges::fill(out, 0.0);
    if (std::ranges::any_of(input.request.v, nonzero) && !directional(input, source, work, out))
    {
        undefined(out);
    }
}

}
