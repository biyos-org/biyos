#include "tool.hpp"

#include <biyos/biyos.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <iostream>
#include <optional>
#include <random>
#include <span>
#include <sstream>
#include <string>
#include <vector>

namespace
{

using bench::check;
using bench::EnvPtr;
using bench::finish;
using bench::ModelPtr;
using bench::Outcome;

constexpr Outcome kAgree{.name = "agree", .code = 0};
constexpr Outcome kDisagree{.name = "disagree", .code = 1};
constexpr std::uint64_t kSeed = 1;
constexpr std::array kSteps{1e-5, 1e-6};
constexpr double kTolerance = 1e-4;
constexpr double kNoise = 1e-8;
constexpr double kExact = 1e-9;
constexpr double kShortest = 0.5;
constexpr std::size_t kShown = 3;
constexpr int kDropped = 11;
constexpr double kUnit = 0x1.0p-53;

using Values = std::vector<double>;

std::size_t to_size(std::int64_t value)
{
    return static_cast<std::size_t>(value);
}

class Random
{
  public:
    double unit() { return static_cast<double>(engine_() >> kDropped) * kUnit; }
    double uniform(double lower, double upper) { return lower + (upper - lower) * unit(); }
    bool coin() { return (engine_() & 1U) != 0; }

  private:
    std::mt19937_64 engine_{kSeed};
};

struct Pattern
{
    std::vector<BIYOS_offset> counts;
    std::vector<BIYOS_index> indices;
};

struct Problem
{
    BIYOS_env *env;
    BIYOS_model *model;
    std::size_t n;
    std::size_t m;
    Pattern jacobian;
    Pattern hessian;
};

struct Fault
{
    const char *kind;
    std::size_t index;
    double exact;
    double estimate;
};

Pattern jacobian_of(BIYOS_env *env, BIYOS_model *model, std::size_t m)
{
    const auto end = static_cast<BIYOS_index>(m);
    BIYOS_offset nnz = 0;
    check(env, BIYOS_getngpatrg(model, 0, end, &nnz));
    Pattern pattern{std::vector<BIYOS_offset>(m), std::vector<BIYOS_index>(to_size(nnz))};
    check(env, BIYOS_getgpatrg(model, 0, end, nnz, pattern.counts.data(), pattern.indices.data()));
    return pattern;
}

Pattern hessian_of(BIYOS_env *env, BIYOS_model *model, std::size_t n)
{
    const auto end = static_cast<BIYOS_index>(n);
    BIYOS_offset nnz = 0;
    check(env, BIYOS_getnhpatrg(model, 0, end, &nnz));
    Pattern pattern{std::vector<BIYOS_offset>(n), std::vector<BIYOS_index>(to_size(nnz))};
    check(env, BIYOS_gethpatrg(model, 0, end, nnz, pattern.counts.data(), pattern.indices.data()));
    return pattern;
}

Problem problem_of(BIYOS_env *env, BIYOS_model *model)
{
    BIYOS_index n = 0;
    BIYOS_index m = 0;
    check(env, BIYOS_getnvar(model, &n));
    check(env, BIYOS_getnfun(model, &m));
    return {env,
            model,
            to_size(n),
            to_size(m),
            jacobian_of(env, model, to_size(m)),
            hessian_of(env, model, to_size(n))};
}

double inside(double lower, double upper, Random &random)
{
    if (std::isfinite(lower) && std::isfinite(upper))
    {
        return random.uniform(lower, upper);
    }
    if (std::isfinite(lower))
    {
        return lower + random.unit();
    }
    if (std::isfinite(upper))
    {
        return upper - random.unit();
    }
    return random.uniform(-1.0, 1.0);
}

Values point_of(const Problem &problem, Random &random)
{
    Values lower(problem.n);
    Values upper(problem.n);
    const auto end = static_cast<BIYOS_index>(problem.n);
    check(problem.env, BIYOS_getvarbndrg(problem.model, 0, end, lower.data(), upper.data()));
    Values x(problem.n);
    for (std::size_t j = 0; j < problem.n; ++j)
    {
        x[j] = inside(lower[j], upper[j], random);
    }
    return x;
}

Values direction_of(std::size_t n, Random &random)
{
    Values d(n);
    for (double &value : d)
    {
        const double size = random.uniform(kShortest, 1.0);
        value = random.coin() ? size : -size;
    }
    return d;
}

Values shifted(const Values &x, const Values &d, double step)
{
    Values y(x.size());
    for (std::size_t j = 0; j < x.size(); ++j)
    {
        y[j] = x[j] + step * d[j];
    }
    return y;
}

Values central(const Values &plus, const Values &minus, double step)
{
    Values slope(plus.size());
    for (std::size_t k = 0; k < plus.size(); ++k)
    {
        slope[k] = (plus[k] - minus[k]) / (2 * step);
    }
    return slope;
}

Values evalf(const Problem &problem, const Values &x)
{
    Values f(problem.m);
    check(problem.env, BIYOS_evalf(problem.model, x.data(), f.data()));
    return f;
}

Values evalg(const Problem &problem, const Values &x)
{
    Values g(problem.jacobian.indices.size());
    check(problem.env, BIYOS_evalg(problem.model, x.data(), g.data()));
    return g;
}

Values evalh(const Problem &problem, const Values &x, const Values &w)
{
    Values h(problem.hessian.indices.size());
    check(problem.env, BIYOS_evalh(problem.model, x.data(), w.data(), h.data()));
    return h;
}

Values evalhv(const Problem &problem, const Values &x, const Values &w, const Values &v)
{
    Values hv(problem.n);
    check(problem.env, BIYOS_evalhv(problem.model, x.data(), w.data(), v.data(), hv.data()));
    return hv;
}

Values times(const Pattern &pattern, const Values &g, const Values &d)
{
    Values out(pattern.counts.size());
    std::size_t at = 0;
    for (std::size_t k = 0; k < out.size(); ++k)
    {
        for (BIYOS_offset c = 0; c < pattern.counts[k]; ++c, ++at)
        {
            out[k] += g[at] * d[to_size(pattern.indices[at])];
        }
    }
    return out;
}

Values transposed(const Pattern &pattern, const Values &g, const Values &w, std::size_t n)
{
    Values out(n);
    std::size_t at = 0;
    for (std::size_t k = 0; k < pattern.counts.size(); ++k)
    {
        for (BIYOS_offset c = 0; c < pattern.counts[k]; ++c, ++at)
        {
            out[to_size(pattern.indices[at])] += w[k] * g[at];
        }
    }
    return out;
}

Values lower_times(const Pattern &pattern, const Values &h, const Values &d)
{
    Values out(pattern.counts.size());
    std::size_t at = 0;
    for (std::size_t col = 0; col < out.size(); ++col)
    {
        for (BIYOS_offset c = 0; c < pattern.counts[col]; ++c, ++at)
        {
            const std::size_t row = to_size(pattern.indices[at]);
            out[row] += h[at] * d[col];
            if (row != col)
            {
                out[col] += h[at] * d[row];
            }
        }
    }
    return out;
}

std::vector<Values> slopes_of(const Problem &problem, const Values &x, const Values &d)
{
    std::vector<Values> slopes;
    for (const double step : kSteps)
    {
        const Values plus = evalf(problem, shifted(x, d, step));
        const Values minus = evalf(problem, shifted(x, d, -step));
        slopes.push_back(central(plus, minus, step));
    }
    return slopes;
}

std::vector<Values> curvatures_of(const Problem &problem,
                                  const Values &x,
                                  const Values &d,
                                  const Values &w)
{
    std::vector<Values> curvatures;
    for (const double step : kSteps)
    {
        const Values plus = evalg(problem, shifted(x, d, step));
        const Values minus = evalg(problem, shifted(x, d, -step));
        const Values up = transposed(problem.jacobian, plus, w, problem.n);
        const Values down = transposed(problem.jacobian, minus, w, problem.n);
        curvatures.push_back(central(up, down, step));
    }
    return curvatures;
}

bool finite_everywhere(double value, const std::vector<Values> &estimates, std::size_t k)
{
    return std::isfinite(value) &&
           std::ranges::all_of(estimates, [k](const Values &e) { return std::isfinite(e[k]); });
}

Values weights_of(const Values &f, const std::vector<Values> &slopes, Random &random)
{
    Values w(f.size());
    for (std::size_t k = 0; k < f.size(); ++k)
    {
        if (finite_everywhere(f[k], slopes, k))
        {
            w[k] = random.uniform(-1.0, 1.0);
        }
    }
    return w;
}

Values sizes_of(const Values &values)
{
    Values sizes(values.size());
    for (std::size_t k = 0; k < values.size(); ++k)
    {
        sizes[k] = std::isfinite(values[k]) ? std::abs(values[k]) : 0.0;
    }
    return sizes;
}

double largest(const Values &values)
{
    const Values sizes = sizes_of(values);
    return sizes.empty() ? 0.0 : (std::ranges::max)(sizes);
}

bool apart(double exact, double estimate, double floor)
{
    if (!std::isfinite(exact) || !std::isfinite(estimate))
    {
        return false;
    }
    const double scale = (std::max)({1.0, std::abs(exact), std::abs(estimate), floor});
    return std::abs(exact - estimate) > kTolerance * scale;
}

bool apart_everywhere(double exact,
                      const std::vector<Values> &estimates,
                      std::size_t k,
                      double size)
{
    for (std::size_t s = 0; s < kSteps.size(); ++s)
    {
        if (!apart(exact, estimates[s][k], kNoise * size / kSteps[s]))
        {
            return false;
        }
    }
    return true;
}

void add_faults(const char *kind,
                const Values &exact,
                const std::vector<Values> &estimates,
                const Values &sizes,
                std::vector<Fault> &faults)
{
    for (std::size_t k = 0; k < exact.size(); ++k)
    {
        if (apart_everywhere(exact[k], estimates, k, sizes[k]))
        {
            faults.push_back({kind, k, exact[k], estimates.front()[k]});
        }
    }
}

void add_mismatches(const Values &lower, const Values &product, std::vector<Fault> &faults)
{
    for (std::size_t j = 0; j < product.size(); ++j)
    {
        const double gap = std::abs(lower[j] - product[j]);
        if (std::isfinite(gap) && gap > kExact * (std::max)(1.0, std::abs(product[j])))
        {
            faults.push_back({"evalh", j, lower[j], product[j]});
        }
    }
}

std::vector<Fault> faults_of(const Problem &problem)
{
    Random random;
    const Values x = point_of(problem, random);
    const Values d = direction_of(problem.n, random);
    const Values f = evalf(problem, x);
    const Values g = evalg(problem, x);
    const std::vector<Values> slopes = slopes_of(problem, x, d);
    const Values w = weights_of(f, slopes, random);
    const Values hv = evalhv(problem, x, w, d);
    const Values gradient = transposed(problem.jacobian, g, w, problem.n);
    std::vector<Fault> faults;
    add_faults("grad", times(problem.jacobian, g, d), slopes, sizes_of(f), faults);
    const Values sizes(problem.n, largest(gradient));
    add_faults("hess", hv, curvatures_of(problem, x, d, w), sizes, faults);
    add_mismatches(lower_times(problem.hessian, evalh(problem, x, w), d), hv, faults);
    return faults;
}

std::string report_of(const std::vector<Fault> &faults)
{
    std::ostringstream text;
    text.precision(10);
    text << faults.size() << " faults:";
    const std::size_t shown = (std::min)(kShown, faults.size());
    for (std::size_t k = 0; k < shown; ++k)
    {
        const Fault &fault = faults[k];
        text << (k == 0 ? " " : ", ") << fault.kind << ' ' << fault.index << ' ' << fault.exact
             << " against " << fault.estimate;
    }
    return text.str();
}

int derivs(const bench::Arguments &arguments)
{
    const EnvPtr env = bench::new_env();
    bench::Stopwatch watch;
    const ModelPtr model = bench::read_model(env.get(), arguments.source.c_str(), arguments.format);
    watch.lap("read");
    const std::vector<Fault> faults = faults_of(problem_of(env.get(), model.get()));
    watch.lap("eval");
    if (faults.empty())
    {
        return finish(kAgree, watch.times());
    }
    return finish(kDisagree, watch.times(), report_of(faults));
}

}

int main(int argc, char **argv)
{
    const std::span<char *const> given(argv, static_cast<std::size_t>(argc));
    const std::optional<bench::Arguments> arguments = bench::arguments_of(given.subspan(1));
    if (!arguments)
    {
        std::cerr << "usage: derivs [--scratch <folder>] <file> [fixed|nl|cbf]\n";
        return bench::kError.code;
    }
    try
    {
        return derivs(*arguments);
    }
    catch (const std::exception &error)
    {
        std::cerr << error.what() << '\n';
        return bench::kError.code;
    }
}
