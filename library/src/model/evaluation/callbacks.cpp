#include "model/evaluation/callbacks.hpp"

#include "core/env/check.hpp"
#include "core/env/error.hpp"
#include "core/numbers.hpp"
#include "core/options/options.hpp"
#include "core/text/text.hpp"
#include "model/expressions/callbacks.hpp"
#include "model/model.hpp"
#include "model/utils/checks.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <limits>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace biyos::evaluation
{

namespace
{

const Routine &function_of(const Callback &callback, Part part) noexcept
{
    switch (part)
    {
    case Part::Function:
        return callback.function;
    case Part::Jacobian:
        return callback.jacobian;
    case Part::Hessian:
        return callback.hessian;
    case Part::Product:
        return callback.hessian_product;
    }
    return callback.function;
}

std::string_view name_of(Part part) noexcept
{
    switch (part)
    {
    case Part::Function:
        return "function";
    case Part::Jacobian:
        return "Jacobian";
    case Part::Hessian:
        return "Hessian";
    case Part::Product:
        return "Hessian product";
    }
    return "function";
}

std::string_view missing(Part part) noexcept
{
    switch (part)
    {
    case Part::Function:
        return "has no function";
    case Part::Jacobian:
        return "has no Jacobian and no function";
    case Part::Hessian:
        return "has no Hessian and no Jacobian";
    case Part::Product:
        return "has no Hessian product, no Hessian and no Jacobian";
    }
    return "has no function";
}

bool zero(const std::optional<std::vector<IndexPair>> &pairs) noexcept
{
    return pairs && pairs->empty();
}

bool available(const Callback &callback, Part part) noexcept
{
    switch (part)
    {
    case Part::Function:
        return has(callback, Part::Function);
    case Part::Jacobian:
        return has(callback, Part::Jacobian) || has(callback, Part::Function) ||
               zero(callback.jacobian_pairs);
    case Part::Hessian:
        return has(callback, Part::Hessian) || has(callback, Part::Jacobian) ||
               zero(callback.hessian_pairs);
    case Part::Product:
        return has(callback, Part::Product) || available(callback, Part::Hessian);
    }
    return false;
}

bool infinite(Real value) noexcept
{
    return !std::isfinite(value);
}

bool never() noexcept
{
    return false;
}

void check_finite(const Checker &checker, Index index, Part part, std::span<const Real> out)
{
    if (!checker.active(Checking::Cheap))
    {
        return;
    }
    const auto bad = std::ranges::find_if(out, infinite);
    if (bad == out.end())
    {
        return;
    }
    const std::string object = item("callback", index);
    const std::string values = std::string(name_of(part)) + " output " +
                               text_of(bad - out.begin()) + " is " + text_of(*bad);
    const auto described = [&values]() -> std::string_view { return values; };
    checker
        .require(Checking::Cheap, ErrorKind::Callback, "finite output", object, never, described);
}

int status_of(const Callback &callback, Part part, const Request &request, std::span<Real> out)
{
    std::ranges::fill(out, 0.0);
    return function_of(callback, part)(request, out, callback.data);
}

[[noreturn]] void fail(Index index, Part part, int status, std::string_view purpose)
{
    const std::string reason =
        std::string(name_of(part)) + " returned " + text_of(status) + std::string(purpose);
    throw Error(ErrorKind::Callback, item("callback", index), reason);
}

bool computed(const Callback &callback, Part part, const Request &request, std::span<Real> out)
{
    const int status = status_of(callback, part, request, out);
    if (status < 0)
    {
        fail(request.callback, part, status, "");
    }
    if (status > 0)
    {
        std::ranges::fill(out, std::numeric_limits<Real>::quiet_NaN());
        return false;
    }
    return true;
}

}

bool has(const Callback &callback, Part part) noexcept
{
    return static_cast<bool>(function_of(callback, part));
}

void require(const Callback &callback, Index index, Part part)
{
    if (!available(callback, part))
    {
        throw Error(ErrorKind::Unsupported, item("callback", index), std::string(missing(part)));
    }
}

void require(const Model &model, Part part)
{
    for (Index c = 0; c < model.n_callbacks(); ++c)
    {
        require(model.callback(c), c, part);
    }
}

void evaluate(const Callback &callback, Part part, const Request &request, std::span<Real> out)
{
    computed(callback, part, request, out);
}

void evaluate(const Checker &checker,
              const Callback &callback,
              Part part,
              const Request &request,
              std::span<Real> out)
{
    if (computed(callback, part, request, out))
    {
        check_finite(checker, request.callback, part, out);
    }
}

bool sample(const Checker &checker,
            const Callback &callback,
            Part part,
            const Request &request,
            std::span<Real> out)
{
    const int status = status_of(callback, part, request, out);
    if (status < 0)
    {
        fail(request.callback, part, status, " for finite differences");
    }
    if (status > 0)
    {
        return false;
    }
    check_finite(checker, request.callback, part, out);
    return true;
}

std::size_t widest(const Model &model, std::span<const differences::Pairs> pairs)
{
    std::size_t size = 0;
    for (Index c = 0; c < model.n_callbacks(); ++c)
    {
        const Callback &callback = model.callback(c);
        const differences::Pairs &held = pairs[to_size(c)];
        size =
            (std::max)({size,
                        callback.covered.size(),
                        held.jacobian.size(),
                        held.hessian.size(),
                        callback.dense ? to_size(model.n_variables()) : callback.variables.size()});
    }
    return size;
}

std::span<const Real> gather(std::span<const Index> indices,
                             std::span<const Real> values,
                             std::span<Real> into) noexcept
{
    for (std::size_t i = 0; i < indices.size(); ++i)
    {
        into[i] = values[to_size(indices[i])];
    }
    return into.first(indices.size());
}

std::span<const Real> inputs_of(const Callback &callback,
                                std::span<const Real> values,
                                std::span<Real> into) noexcept
{
    if (callback.dense || values.empty())
    {
        return values;
    }
    return gather(callback.variables, values, into);
}

void scatter(const Callback &callback, std::span<const Real> out, std::span<Real> hv) noexcept
{
    for (std::size_t i = 0; i < out.size(); ++i)
    {
        hv[callback.dense ? i : to_size(callback.variables[i])] += out[i];
    }
}

}
