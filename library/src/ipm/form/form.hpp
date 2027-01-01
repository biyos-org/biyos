#pragma once

#include "core/numbers.hpp"
#include "core/numeric/tolerances.hpp"
#include "core/options/lookup.hpp"
#include "core/timing/timer.hpp"
#include "ipm/form/layout.hpp"
#include "ipm/form/problem.hpp"
#include "ipm/form/slices.hpp"
#include "linalg/sparse/columns.hpp"
#include "linalg/sparse/pattern.hpp"

#include <optional>
#include <span>
#include <vector>

namespace biyos::ipm
{

struct Counts
{
    Index variables = 0;
    Index rows = 0;
    Index slacks = 0;
};

struct Box
{
    std::vector<Real> lower;
    std::vector<Real> upper;
};

struct Records
{
    Box box;
    std::vector<Band> own;
    std::vector<Extent> extents;
};

struct Multipliers
{
    std::vector<Real> rows;
    std::vector<Real> variables;
};

struct Original
{
    Records variables;
    Records rows;
    Multipliers multipliers;
};

struct Relaxed
{
    Box x;
    Box s;
    Box edges;
    std::vector<Real> targets;
};

struct Indices
{
    std::vector<Index> lower;
    std::vector<Index> upper;
};

struct Finite
{
    Indices x;
    Indices s;
};

struct Values
{
    Real objective = 0.0;
    std::vector<Real> gradient;
    std::vector<Real> rows;
    std::vector<Real> jacobian;
    std::optional<Real> restoration;
};

struct Pressure
{
    std::span<const Real> x;
    std::span<const Real> s;
    std::span<const Real> lambda;
    Real absorbed = 0.0;
};

class Form
{
  public:
    static Form build(Problem &problem, const Lookup &lookup, Timing timing);
    static Form build(Problem &elastic, const Form &outer, const Lookup &lookup, Timing timing);
    Form spread(Real share, const Lookup &lookup) const;

    Counts counts() const noexcept;
    const Layout &layout() const noexcept;
    const Original &original() const noexcept;
    const Relaxed &relaxed() const noexcept;
    const Finite &finite() const noexcept;
    std::span<const Slice> slices() const noexcept;
    const linalg::Columns &jacobian_pattern() const noexcept;
    const linalg::Pattern &hessian_pattern() const noexcept;

    Values values() const;
    void expand(std::span<const Real> x, std::span<Real> full) const noexcept;
    void evaluate(std::span<const Real> x, Values &values, Timing timing);
    void values_at(std::span<const Real> x, Values &values, Timing timing);
    Real trial_at(std::span<const Real> x, std::span<Real> rows);
    void rows_at(std::span<const Real> x, std::span<Real> rows);
    void rows(std::span<const Real> x, std::span<Real> rows, Timing timing);
    void jacobian_at(std::span<const Real> x, std::span<Real> values);
    void hessian_at(std::span<const Real> x,
                    Real weight,
                    std::span<const Real> weights,
                    std::span<Real> values);
    void hessian(std::span<const Real> x,
                 Real weight,
                 std::span<const Real> weights,
                 std::span<Real> values,
                 Timing timing);
    bool weighted() const;
    bool reweight(const Standing &standing, std::span<const Real> x);
    bool linear() const;
    bool affine() const;
    bool loosen(std::span<const Real> x,
                std::span<const Real> rows,
                std::span<Real> s,
                const Tolerances &tolerances) noexcept;
    bool tighten(std::span<Real> x, std::span<Real> s, const Pressure &pressure) noexcept;
    void adopt(const Form &outer);
    void reset(const Lookup &lookup);

  private:
    Form(Problem &problem, Layout layout, Real share, const Lookup &lookup);

    bool tighten_targets(const Pressure &pressure) noexcept;
    void publish() noexcept;
    bool loosen_variables(std::span<const Real> x, const Tolerances &tolerances) noexcept;
    bool loosen_rows(std::span<const Real> rows,
                     std::span<Real> s,
                     const Tolerances &tolerances) noexcept;

    struct Workspace
    {
        std::vector<Real> x;
        std::vector<Real> gradient;
        std::vector<Real> jacobian;
        std::vector<Real> hessian;
    };

    Problem &problem_;
    Original original_;
    Layout layout_;
    Relaxed relaxed_;
    Finite finite_;
    std::vector<Slice> slices_;
    Reduced<linalg::Columns> jacobian_;
    std::optional<Reduced<linalg::Pattern>> hessian_;
    Workspace work_;
};

}
