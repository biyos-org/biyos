#pragma once

#include "core/numbers.hpp"
#include "core/timing/deadline.hpp"
#include "core/timing/timer.hpp"
#include "expr/analysis/curvature/shape.hpp"
#include "expr/forms/terms.hpp"
#include "linalg/factor/factor.hpp"

#include <cstddef>
#include <span>
#include <vector>

namespace biyos::relax
{

struct Split
{
    std::vector<QuadraticTerm> convex;
    std::vector<QuadraticTerm> concave;
    std::vector<QuadraticTerm> others;
};

class Components
{
  public:
    Components(Index variables,
               linalg::LinearSolver &solver,
               Timing timing,
               const Deadline *deadline = nullptr);

    Curvature curvature(std::span<const QuadraticTerm> terms);
    Split split(std::span<const QuadraticTerm> terms);

  private:
    using Terms = std::vector<QuadraticTerm>;
    using Groups = std::vector<std::span<const QuadraticTerm>>;

    struct Node
    {
        Index parent = 0;
        Curvature expected = Curvature::Unknown;
        Curvature proved = Curvature::Unknown;
    };

    Index root_of(Index variable) noexcept;
    Node &component_of(const QuadraticTerm &term) noexcept;
    void connect(std::span<const QuadraticTerm> terms) noexcept;
    Curvature common_of(std::span<const QuadraticTerm> terms) noexcept;
    Terms where(std::span<const QuadraticTerm> terms, Curvature Node::*field, Curvature curvature);
    Groups grouped(Terms &terms);
    Groups untested(Terms &terms, std::size_t tested);
    Timer timed(const Groups &groups) const;
    bool proves(std::span<const QuadraticTerm> terms, Curvature curvature);
    void mark(std::span<const QuadraticTerm> terms, Curvature proved) noexcept;
    void prove(std::span<const QuadraticTerm> terms, Curvature curvature);

    std::vector<Node> nodes_;
    linalg::LinearSolver &solver_;
    Timing timing_;
    const Deadline *deadline_;
};

}
