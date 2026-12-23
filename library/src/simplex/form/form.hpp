#pragma once

#include "core/numbers.hpp"
#include "linalg/sparse/columns.hpp"

#include <vector>

namespace biyos::simplex
{

enum class Kind
{
    Fixed,
    Boxed,
    Lower,
    Upper,
    Free
};

struct Matrix
{
    linalg::Columns pattern;
    std::vector<Real> values;
};

struct Objective
{
    std::vector<Real> costs;
    Real constant = 0.0;
};

struct Allowances
{
    std::vector<Real> lower;
    std::vector<Real> upper;
};

struct Bounds
{
    std::vector<Real> lower;
    std::vector<Real> upper;
    Allowances allowances;
};

struct Form
{
    Matrix columns;
    Matrix rows;
    Objective objective;
    Bounds bounds;
    std::vector<Real> constants;
    std::vector<int> exponents;

    Index m() const noexcept;
    Index n() const noexcept;
};

Form form_of(Matrix columns, Objective objective, Bounds bounds, std::vector<Real> constants);
Matrix transposed(const Matrix &matrix);
Kind kind_of(Real lower, Real upper) noexcept;

}
