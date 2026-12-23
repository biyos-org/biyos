#pragma once

#include "core/numbers.hpp"
#include "core/numeric/tolerances.hpp"
#include "ipm/form/problem.hpp"
#include "model/kinds.hpp"
#include "model/model.hpp"
#include "solver/nlp/referee.hpp"
#include "solver/result.hpp"
#include "tree/search.hpp"

#include <cstddef>
#include <optional>
#include <span>

namespace biyos::solver::search
{

bool inside(ipm::Bounds box, std::size_t column, Real value) noexcept;
bool rounded(const Model &model,
             const Tolerances &tolerances,
             ipm::Bounds box,
             std::span<Real> x) noexcept;
std::optional<tree::Candidate> verified(nlp::Referee &referee, Point &point);

}
