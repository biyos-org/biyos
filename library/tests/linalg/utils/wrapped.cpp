#include "wrapped.hpp"

#include "core/numbers.hpp"
#include "core/timing/deadline.hpp"
#include "core/timing/timer.hpp"
#include "linalg/dense/tile.hpp"
#include "linalg/factor/factor.hpp"
#include "linalg/sparse/block.hpp"
#include "linalg/sparse/pattern.hpp"

#include <memory>
#include <span>
#include <utility>

namespace biyos::test
{

using linalg::Block;
using linalg::LinearSolver;
using linalg::Report;

Wrapped::Wrapped(std::unique_ptr<LinearSolver> inner) : inner_(std::move(inner)) {}

LinearSolver::Capabilities Wrapped::capabilities() const noexcept
{
    return inner_->capabilities();
}

void Wrapped::remember() noexcept
{
    inner_->remember();
}

void Wrapped::recall() noexcept
{
    inner_->recall();
}

void Wrapped::do_analyse(const linalg::Pattern &pattern,
                         const linalg::Hints &hints,
                         Report &,
                         Timing timing)
{
    inner_->analyse(pattern, hints, timing);
}

void Wrapped::do_factor(std::span<const Real> values,
                        Report &report,
                        Timing timing,
                        const Deadline *deadline)
{
    report = inner_->factor(values, timing, deadline);
}

void Wrapped::do_solve(linalg::Part part, linalg::Tile<Real> panel, Timing timing)
{
    Block block(panel.rows(), panel.columns());
    for (Index j = 0; j < panel.columns(); ++j)
    {
        for (Index i = 0; i < panel.rows(); ++i)
        {
            block.at(i, j) = panel.at(i, j);
        }
    }
    inner_->solve(part, block, timing);
    for (Index j = 0; j < panel.columns(); ++j)
    {
        for (Index i = 0; i < panel.rows(); ++i)
        {
            panel.at(i, j) = block.at(i, j);
        }
    }
}

bool Wrapped::do_improve()
{
    return false;
}

}
