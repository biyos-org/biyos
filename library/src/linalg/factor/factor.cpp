#include "linalg/factor/factor.hpp"

#include "core/env/error.hpp"
#include "core/numbers.hpp"
#include "core/text/text.hpp"
#include "core/timing/timer.hpp"
#include "linalg/dense/ldl.hpp"
#include "linalg/dense/tile.hpp"
#include "linalg/sparse/block.hpp"
#include "linalg/sparse/partner.hpp"
#include "linalg/sparse/pattern.hpp"
#include "linalg/sparse/permutation.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace biyos::linalg
{

namespace
{

template <typename T> void check_length(std::string_view what, std::span<const T> items, Index n)
{
    if (!items.empty() && items.size() != to_size(n))
    {
        refuse(std::string(what), text_of(items.size()) + " for size " + text_of(n));
    }
}

void check_signs(Index n, std::span<const std::int8_t> signs)
{
    check_length("signs", signs, n);
    for (std::size_t i = 0; i < signs.size(); ++i)
    {
        if (signs[i] != 1 && signs[i] != -1)
        {
            refuse("sign of " + text_of(i), "is " + text_of(signs[i]) + ", not 1 or -1");
        }
    }
}

void check_order(Index n, std::span<const Index> order)
{
    check_length("order", order, n);
    if (!order.empty())
    {
        static_cast<void>(Permutation(std::vector<Index>(order.begin(), order.end())));
    }
}

void check_scale(Index n, std::span<const Real> scale)
{
    check_length("scale", scale, n);
    for (std::size_t i = 0; i < scale.size(); ++i)
    {
        if (!std::isfinite(scale[i]) || !(scale[i] > 0.0))
        {
            refuse("scale of " + text_of(i), text_of(scale[i]) + " is not positive and finite");
        }
    }
}

void check_hints(Index n, const Hints &hints)
{
    check_signs(n, hints.signs);
    check_pairs(n, hints.pairs);
    check_order(n, hints.order);
    check_scale(n, hints.scale);
}

void check_values(Offset entries, std::span<const Real> values)
{
    if (values.size() != to_size(entries))
    {
        refuse("values", text_of(values.size()) + " for " + text_of(entries) + " entries");
    }
    for (std::size_t k = 0; k < values.size(); ++k)
    {
        if (!std::isfinite(values[k]))
        {
            refuse("value " + text_of(k), "is not finite");
        }
    }
}

void check_indices(std::string_view what, std::span<const Index> indices, Index n)
{
    for (std::size_t k = 0; k < indices.size(); ++k)
    {
        if (indices[k] < 0 || indices[k] >= n)
        {
            refuse(std::string(what) + " " + text_of(k),
                   "index " + text_of(indices[k]) + " out of range");
        }
    }
}

bool divides(Part part) noexcept
{
    switch (part)
    {
    case Part::All:
    case Part::Diagonal:
    case Part::DiagonalUpper:
        return true;
    case Part::Lower:
    case Part::Upper:
        return false;
    }
    return true;
}

struct Count
{
    std::string_view name;
    Index value;
};

[[noreturn]] void wrong(const std::string &reason)
{
    throw Error(ErrorKind::Brick, std::string(LinearSolver::kRole), "reported " + reason);
}

void check_counts(const Report &report, Index size)
{
    const std::array counts{
        Count{.name = "positive", .value = report.inertia.positive},
        Count{.name = "negative", .value = report.inertia.negative},
        Count{.name = "zero", .value = report.inertia.zero},
        Count{.name = "rank", .value = report.rank},
        Count{.name = "perturbed", .value = report.perturbed},
        Count{.name = "delayed", .value = report.delayed},
    };
    for (const Count &count : counts)
    {
        if (count.value < 0 || count.value > size)
        {
            wrong(std::string(count.name) + " " + text_of(count.value) + " for size " +
                  text_of(size));
        }
    }
}

void check_inertia(const Inertia &inertia, Index size)
{
    const Offset sum = Offset{inertia.positive} + inertia.negative + inertia.zero;
    if (sum != size)
    {
        wrong("inertia " + text_of(inertia.positive) + " + " + text_of(inertia.negative) + " + " +
              text_of(inertia.zero) + " for size " + text_of(size));
    }
}

void check_zeros(const Report &report, Index size)
{
    if (report.zeros.size() != to_size(report.inertia.zero))
    {
        wrong(text_of(report.zeros.size()) + " zero pivot rows for zero " +
              text_of(report.inertia.zero));
    }
    for (std::size_t k = 0; k < report.zeros.size(); ++k)
    {
        const Index zero = report.zeros[k];
        if (zero < 0 || zero >= size)
        {
            wrong("zero pivot " + text_of(zero) + " out of range");
        }
        if (k > 0 && report.zeros[k - 1] == zero)
        {
            wrong("zero pivot " + text_of(zero) + " twice");
        }
    }
}

void check_report(const Report &report, Index size, bool inertia)
{
    check_counts(report, size);
    if (inertia)
    {
        check_inertia(report.inertia, size);
    }
    if (report.claim == Report::Claim::Exact && report.perturbed > 0)
    {
        wrong(text_of(report.perturbed) + " perturbed pivots with an exact claim");
    }
    check_zeros(report, size);
}

void reset(Report &report) noexcept
{
    report.inertia = {.positive = 0, .negative = 0, .zero = 0};
    report.perturbed = 0;
    report.delayed = 0;
    report.rank = 0;
    report.zeros.clear();
    report.claim = Report::Claim::None;
}

}

void settle(Report &report, Index size, bool inertia)
{
    if (report.claim == Report::Claim::None)
    {
        reset(report);
        return;
    }
    if (!inertia)
    {
        report.inertia.positive = 0;
        report.inertia.negative = 0;
    }
    std::ranges::sort(report.zeros);
    check_report(report, size, inertia);
}

void LinearSolver::analyse(const Pattern &pattern, const Hints &hints, Timing timing)
{
    const Timer timer(timing.stream, timing.tree, "linalg", "analyse");
    check_hints(pattern.size(), hints);
    analysed_ = false;
    factored_ = false;
    reset(report_);
    report_.statistics = {};
    report_.zeros.reserve(to_size(pattern.size()));
    do_analyse(pattern, hints, report_, timing);
    size_ = pattern.size();
    entries_ = pattern.entries();
    analysed_ = true;
}

const Report &LinearSolver::factor(std::span<const Real> values, Timing timing)
{
    const Timer timer(timing.stream, timing.tree, "linalg", "factor");
    if (!analysed_)
    {
        refuse("factor", "has no analysis");
    }
    check_values(entries_, values);
    factored_ = false;
    reset(report_);
    do_factor(values, report_, timing);
    settle(report_, size_, capabilities().inertia);
    factored_ = true;
    return report_;
}

void LinearSolver::solve(Part part, Block &block, Timing timing)
{
    const Timer timer(timing.stream, timing.tree, "linalg", "solve");
    if (part != Part::All && !capabilities().partial)
    {
        throw Error(ErrorKind::Unsupported, "solve", "partial solve needs partial");
    }
    check_factored("solve");
    if (block.rows() != size_)
    {
        refuse("solve", side_mismatch(block.rows(), size_));
    }
    if (divides(part) && !report_.zeros.empty())
    {
        refuse("solve", "factor has " + text_of(report_.zeros.size()) + " zero pivots");
    }
    const Tile<Real> whole = tile_of(block);
    for (Index start = 0; start < block.columns(); start += kPanel)
    {
        const Index width = (std::min)(kPanel, block.columns() - start);
        do_solve(part, whole.part(0, start, {size_, width}), timing);
    }
}

void LinearSolver::solve_sparse(const Side &side,
                                std::span<const Index> wanted,
                                std::span<Real> solution,
                                Timing timing)
{
    const Timer timer(timing.stream, timing.tree, "linalg", "solve");
    if (!capabilities().sparse_side)
    {
        throw Error(ErrorKind::Unsupported, "solve", "sparse right side needs sparse_side");
    }
    check_factored("solve");
    if (side.values.size() != side.rows.size())
    {
        refuse("side",
               text_of(side.values.size()) + " values for " + text_of(side.rows.size()) + " rows");
    }
    if (solution.size() != wanted.size())
    {
        refuse("solution",
               text_of(solution.size()) + " values for " + text_of(wanted.size()) + " components");
    }
    check_indices("side row", side.rows, size_);
    check_indices("component", wanted, size_);
    do_sparse(side, wanted, solution, timing);
}

bool LinearSolver::improve()
{
    return do_improve();
}

void LinearSolver::do_sparse(const Side &, std::span<const Index>, std::span<Real>, Timing)
{
    throw Error(ErrorKind::Internal, "solve", "sparse_side is claimed but not provided");
}

void LinearSolver::check_factored(std::string_view call) const
{
    if (!factored_)
    {
        refuse(std::string(call), "has no factor");
    }
    if (report_.claim == Report::Claim::None)
    {
        refuse(std::string(call), "factor claims nothing");
    }
}

}
