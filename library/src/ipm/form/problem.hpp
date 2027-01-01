#pragma once

#include "cones/kinds.hpp"
#include "core/numbers.hpp"
#include "core/numeric/tolerances.hpp"
#include "ipm/form/relaxation.hpp"
#include "linalg/sparse/columns.hpp"
#include "linalg/sparse/pattern.hpp"

#include <optional>
#include <span>
#include <vector>

namespace biyos::ipm
{

struct Bounds
{
    std::span<const Real> lower;
    std::span<const Real> upper;
    std::span<const Band> own;
};

struct MultiplierStarts
{
    std::span<const Real> rows;
    std::span<const Real> variables;
};

struct Shape
{
    Index variables = 0;
    Index rows = 0;
};

struct Standing
{
    Real mu = 0.0;
    std::span<const Real> slopes = {};
    bool refused = false;
    bool restored = false;
};

enum class Carrier
{
    Variable,
    Row,
};

struct Member
{
    Carrier carrier = Carrier::Variable;
    Index index = 0;
    Real sign = 1.0;
    Real offset = 0.0;
};

struct Conic
{
    ConeKind kind = ConeKind::Nonnegative;
    std::vector<Real> parameters;
    std::vector<Member> members;
};

class Problem
{
  public:
    Problem() = default;
    Problem(const Problem &) = delete;
    Problem &operator=(const Problem &) = delete;
    virtual ~Problem() = default;

    virtual Shape shape() const = 0;
    virtual Bounds variable_bounds() const = 0;
    virtual Bounds row_bounds() const = 0;
    virtual MultiplierStarts multiplier_starts() const = 0;
    virtual const linalg::Columns &jacobian_pattern() const = 0;
    virtual const linalg::Pattern &hessian_pattern() const = 0;

    virtual Real objective(std::span<const Real> x) = 0;
    virtual void gradient(std::span<const Real> x, std::span<Real> g) = 0;
    virtual void rows(std::span<const Real> x, std::span<Real> values) = 0;
    virtual Real trial(std::span<const Real> x, std::span<Real> values)
    {
        const Real value = objective(x);
        rows(x, values);
        return value;
    }
    virtual void jacobian(std::span<const Real> x, std::span<Real> values) = 0;
    virtual void hessian(std::span<const Real> x,
                         Real weight,
                         std::span<const Real> weights,
                         std::span<Real> values) = 0;
    virtual bool weighted() const { return false; }
    virtual bool reweight(const Standing &, std::span<const Real>) { return false; }
    virtual void follow(const Bounds &) noexcept {}
    virtual std::vector<Extent> extents(const Bounds &) const { return {}; }
    virtual std::optional<Real> restoration_scale(std::span<const Real>) const
    {
        return std::nullopt;
    }
    virtual bool linear() const { return false; }
    virtual bool affine() const { return false; }
    virtual std::span<const Conic> cones() const { return {}; }
};

}
