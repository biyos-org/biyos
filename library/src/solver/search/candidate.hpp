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
#include <vector>

namespace biyos::solver::search
{

struct Pins
{
    std::vector<Real> lower;
    std::vector<Real> upper;
};

std::optional<Real> pin_of(VariableKind kind,
                           Real value,
                           Box node,
                           const Tolerances &tolerances) noexcept;
bool inside(ipm::Bounds box, std::size_t column, Real value) noexcept;
bool rounded(const Model &model,
             const Tolerances &tolerances,
             ipm::Bounds box,
             std::span<Real> x) noexcept;
bool integral(const Model &model, const Tolerances &tolerances, std::span<const Real> x) noexcept;
bool pin(const Model &model,
         const Tolerances &tolerances,
         const tree::Box &box,
         std::span<const Real> x,
         Pins &pins);
bool better(const tree::Candidate &one, const tree::Candidate &other) noexcept;
std::optional<tree::Candidate> verified(nlp::Referee &referee, Point &point);

}
