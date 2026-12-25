#pragma once

#include "core/numbers.hpp"
#include "solver/nlp/build/problem.hpp"

#include <vector>

namespace biyos::test
{

std::vector<Real> gradient_of(solver::nlp::Problem &problem, const std::vector<Real> &x);
std::vector<Real> rows_of(solver::nlp::Problem &problem, const std::vector<Real> &x);
void expect_gradient(solver::nlp::Problem &problem, const std::vector<Real> &x);
void expect_jacobian(solver::nlp::Problem &problem, const std::vector<Real> &x);
void expect_hessian(solver::nlp::Problem &problem,
                    const std::vector<Real> &x,
                    Real weight,
                    const std::vector<Real> &weights);
void expect_derivatives(solver::nlp::Problem &problem,
                        const std::vector<Real> &x,
                        const std::vector<Real> &weights);

}
