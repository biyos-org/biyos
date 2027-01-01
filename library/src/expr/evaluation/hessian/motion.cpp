#include "expr/evaluation/hessian/motion.hpp"

#include "core/numbers.hpp"
#include "expr/evaluation/derivatives/value.hpp"
#include "expr/evaluation/hessian/pattern.hpp"
#include "expr/evaluation/hessian/tangents.hpp"
#include "expr/evaluation/hessian/trace.hpp"
#include "expr/evaluation/hessian/work.hpp"
#include "expr/tape/frame.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <span>
#include <utility>
#include <vector>

namespace biyos
{

namespace
{

constexpr Real kNan = (std::numeric_limits<Real>::quiet_NaN)();
constexpr std::array<Real, kLanes> kRest{};

template <std::size_t W> using Fixed = std::span<const Real, W>;
template <std::size_t W> using Lanes = std::span<Real, W>;

template <std::size_t W> Lanes<W> lanes_of(std::vector<Real> &items, std::size_t k) noexcept
{
    return std::span(items).subspan(k * W).template first<W>();
}

template <std::size_t W> Fixed<W> tangent_of(const Motion &motion, std::uint32_t row) noexcept
{
    const std::span<const Real> rest(kRest);
    const std::span<const Real> tangents(motion.tangents);
    return motion.moved[row] != 0 ? tangents.subspan(row * W).template first<W>()
                                  : rest.template first<W>();
}

template <bool Finite> Real times(Real tangent, Real factor) noexcept
{
    if constexpr (Finite)
    {
        return tangent * factor;
    }
    else
    {
        return scaled(tangent, factor);
    }
}

template <std::size_t W, typename F> void store(Lanes<W> into, F value) noexcept
{
    std::array<Real, W> lanes;
    for (std::size_t l = 0; l < W; ++l)
    {
        lanes[l] = value(l);
    }
    std::ranges::copy(lanes, into.begin());
}

template <std::size_t W, bool Finite>
void stretch(Lanes<W> into, Fixed<W> x, Real bend, Real adjoint) noexcept
{
    store<W>(into, [=](std::size_t l) { return adjoint * times<Finite>(x[l], bend); });
}

template <std::size_t W, bool Finite>
void blend(Lanes<W> into, Fixed<W> x, Real along, Fixed<W> y, Real across, Real adjoint) noexcept
{
    const auto both = [=](std::size_t l)
    { return adjoint * (times<Finite>(x[l], along) + times<Finite>(y[l], across)); };
    store<W>(into, both);
}

template <std::size_t W, bool Finite>
bool curve(const Move &move, std::span<const Edge> edges, Motion &motion) noexcept
{
    const std::uint32_t first = edges.front().row;
    const std::uint32_t second = edges.back().row;
    if (motion.moved[first] == 0 && motion.moved[second] == 0)
    {
        return false;
    }
    const Bends bends = move.bends;
    const Real adjoint = move.adjoint;
    const Fixed<W> x = tangent_of<W>(motion, first);
    const Fixed<W> y = tangent_of<W>(motion, second);
    const Lanes<W> top = lanes_of<W>(motion.curves, move.curves);
    if (edges.size() == 1)
    {
        stretch<W, Finite>(top, x, bends.xx, adjoint);
        return true;
    }
    const Lanes<W> bottom = lanes_of<W>(motion.curves, move.curves + 1);
    switch (move.bending)
    {
    case Bending::None:
        return false;
    case Bending::Full:
        blend<W, Finite>(top, x, bends.xx, y, bends.xy, adjoint);
        blend<W, Finite>(bottom, x, bends.xy, y, bends.yy, adjoint);
        return true;
    case Bending::Quotient:
        stretch<W, Finite>(top, y, bends.xy, adjoint);
        blend<W, Finite>(bottom, x, bends.xy, y, bends.yy, adjoint);
        return true;
    case Bending::Cross:
        stretch<W, Finite>(top, y, bends.xy, adjoint);
        stretch<W, Finite>(bottom, x, bends.xy, adjoint);
        return true;
    }
    return false;
}

template <std::size_t W, bool Finite>
bool carry(const Move &move, std::span<const Edge> edges, Motion &motion) noexcept
{
    std::array<Real, W> total{};
    bool moved = false;
    for (const Edge &edge : edges)
    {
        if (motion.moved[edge.row] == 0)
        {
            continue;
        }
        const Fixed<W> tangent = tangent_of<W>(motion, edge.row);
        for (std::size_t l = 0; l < W; ++l)
        {
            total[l] += times<Finite>(tangent[l], edge.slope);
        }
        moved = true;
    }
    if (moved)
    {
        std::ranges::copy(total, lanes_of<W>(motion.tangents, move.target).begin());
    }
    return moved;
}

template <std::size_t W, bool Finite> void climb(const Trace &trace, Motion &motion) noexcept
{
    for (std::size_t m = 0; m < trace.length; ++m)
    {
        const Move &move = trace.moves[m];
        const std::span<const Edge> edges = edges_of(trace, m);
        motion.bent[m] = move.bending != Bending::None && curve<W, Finite>(move, edges, motion);
        if (move.flows)
        {
            motion.moved[move.target] =
                move.kind != MoveKind::Still && carry<W, Finite>(move, edges, motion);
        }
    }
}

template <std::size_t W> Lanes<W> reach(Motion &motion, std::uint32_t row) noexcept
{
    const Lanes<W> into = lanes_of<W>(motion.adjoints, row);
    if (std::exchange(motion.reached[row], std::uint8_t{1}) == 0)
    {
        std::ranges::fill(into, 0.0);
    }
    return into;
}

template <std::size_t W>
void undo(std::span<const Edge> edges, std::size_t first, Motion &motion) noexcept
{
    for (const Edge &edge : edges)
    {
        if (edge.last >= first)
        {
            std::ranges::fill(reach<W>(motion, edge.row), kNan);
        }
    }
}

template <std::size_t W, bool Finite>
void pass(const Move &move, std::span<const Edge> edges, std::size_t first, Motion &motion) noexcept
{
    std::array<Real, W> held{};
    std::ranges::copy(lanes_of<W>(motion.adjoints, move.target), held.begin());
    for (const Edge &edge : edges)
    {
        if (edge.last < first)
        {
            continue;
        }
        const Lanes<W> into = reach<W>(motion, edge.row);
        const Real slope = edge.slope;
        store<W>(into, [=](std::size_t l) { return into[l] + times<Finite>(held[l], slope); });
    }
}

template <std::size_t W>
void drop(const Move &move, std::span<const Edge> edges, std::size_t first, Motion &motion) noexcept
{
    for (std::size_t k = 0; k < edges.size(); ++k)
    {
        if (edges[k].last < first)
        {
            continue;
        }
        const Lanes<W> curve = lanes_of<W>(motion.curves, move.curves + k);
        const Lanes<W> into = reach<W>(motion, edges[k].row);
        store<W>(into, [=](std::size_t l) { return into[l] + curve[l]; });
    }
}

template <std::size_t W, bool Finite>
void fall(const Trace &trace, std::size_t first, Motion &motion) noexcept
{
    for (std::size_t m = trace.length; m > 0; --m)
    {
        const Move &move = trace.moves[m - 1];
        const std::span<const Edge> edges = edges_of(trace, m - 1);
        const bool flows =
            move.flows && std::exchange(motion.reached[move.target], std::uint8_t{0}) != 0;
        if (move.undefined)
        {
            undo<W>(edges, first, motion);
            continue;
        }
        if (flows)
        {
            pass<W, Finite>(move, edges, first, motion);
        }
        if (motion.bent[m - 1] != 0)
        {
            drop<W>(move, edges, first, motion);
        }
    }
}

template <std::size_t W> void sweep(const Trace &trace, std::size_t first, Motion &motion) noexcept
{
    if (trace.finite)
    {
        climb<W, true>(trace, motion);
        fall<W, true>(trace, first, motion);
    }
    else
    {
        climb<W, false>(trace, motion);
        fall<W, false>(trace, first, motion);
    }
}

using Sweep = void (*)(const Trace &trace, std::size_t first, Motion &motion) noexcept;

constexpr std::array<Sweep, 5> kSweeps{sweep<1>, sweep<2>, sweep<4>, sweep<8>, sweep<16>};
static_assert(std::size_t{1} << (kSweeps.size() - 1) == kLanes);

}

Motion::Motion(const Trace &trace, TraceSize longest, std::size_t count)
    : lanes((std::min)(count, kLanes)), stride(std::bit_ceil(lanes)),
      tangents(sized(trace.rows, stride), 0.0), adjoints(sized(trace.rows, stride), 0.0),
      curves(sized(longest.curves, stride), 0.0), moved(trace.rows, 0), reached(trace.rows, 0),
      bent(longest.moves, 0)
{
}

void seed_tangent(std::size_t row, std::size_t lane, Real value, Motion &motion) noexcept
{
    const std::span<Real> tangent = biyos::row(std::span(motion.tangents), row, motion.stride);
    if (std::exchange(motion.moved[row], std::uint8_t{1}) == 0)
    {
        std::ranges::fill(tangent, 0.0);
    }
    tangent[lane] = value;
}

void move_tangents(const Trace &trace, std::size_t first, Motion &motion) noexcept
{
    kSweeps[static_cast<std::size_t>(std::countr_zero(motion.stride))](trace, first, motion);
    std::ranges::fill(std::span(motion.moved).first(trace.variables), std::uint8_t{0});
    for (std::size_t row = first; row < trace.variables; ++row)
    {
        if (std::exchange(motion.reached[row], std::uint8_t{0}) == 0)
        {
            std::ranges::fill(biyos::row(std::span(motion.adjoints), row, motion.stride), 0.0);
        }
    }
}

}
