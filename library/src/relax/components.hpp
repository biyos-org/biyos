#pragma once

#include "core/numbers.hpp"
#include "core/timing/deadline.hpp"
#include "core/timing/timer.hpp"
#include "expr/analysis/curvature/shape.hpp"
#include "expr/forms/terms.hpp"
#include "linalg/factor/factor.hpp"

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
        Curvature curvature = Curvature::Unknown;
        bool kept = false;
    };

    Index root_of(Index variable) noexcept;
    Node &component_of(const QuadraticTerm &term) noexcept;
    void connect(std::span<const QuadraticTerm> terms) noexcept;
    Curvature common_of(std::span<const QuadraticTerm> terms) noexcept;
    bool proves(std::span<const QuadraticTerm> terms, Curvature curvature);
    void keep(std::span<const QuadraticTerm> terms, bool kept) noexcept;
    Terms kept_of(std::span<const QuadraticTerm> terms);
    Terms candidates(std::span<const QuadraticTerm> terms, Curvature curvature);
    Groups grouped(Terms &terms);
    void test_apart(Terms terms, Curvature curvature);
    Terms part(std::span<const QuadraticTerm> terms, Curvature curvature);

    std::vector<Node> nodes_;
    linalg::LinearSolver &solver_;
    Timing timing_;
    const Deadline *deadline_;
};

}
