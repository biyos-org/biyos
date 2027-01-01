#pragma once

#include "core/numbers.hpp"
#include "core/numeric/tolerances.hpp"
#include "expr/evaluation/derivatives/value.hpp"
#include "expr/evaluation/hessian/pattern.hpp"
#include "expr/evaluation/hessian/tangents.hpp"
#include "expr/tape/tape.hpp"

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace biyos
{

enum class MoveKind : std::uint8_t
{
    Loose,
    Strict,
    Still,
};

struct Edge
{
    Real slope;
    std::uint32_t row;
    std::uint32_t last;
};

struct Move
{
    Bends bends;
    Real adjoint;
    std::size_t edges;
    std::size_t curves;
    std::uint32_t target;
    Bending bending;
    MoveKind kind;
    bool flows;
    bool undefined;
};

struct TraceSize
{
    std::size_t moves;
    std::size_t edges;
    std::size_t curves;
};

struct Trace
{
    std::vector<Move> moves;
    std::vector<Edge> edges;
    std::size_t length;
    std::size_t variables;
    std::size_t rows;
    bool finite;
};

struct TraceRows
{
    std::uint32_t slots;
    std::uint32_t chained;
    std::uint32_t pinned;
};

struct Tracer
{
    Tracer(const Tape &tape, TraceSize longest);

    Workspace workspace;
    Trace trace;
    TraceRows rows;
    std::vector<std::uint32_t> places;
    std::vector<std::uint32_t> occupants;
    std::vector<std::uint32_t> pinned;
    std::vector<std::uint32_t> last;
    std::vector<Real> adjoints;
    std::vector<std::uint8_t> flows;
};

inline std::span<const Edge> edges_of(const Trace &trace, std::size_t m) noexcept
{
    const std::size_t begin = trace.moves[m].edges;
    return std::span(trace.edges).subspan(begin, trace.moves[m + 1].edges - begin);
}

TraceSize longest_of(const Tape &tape);
void trace_element(const Tape &tape,
                   Offset element,
                   std::span<const Real> point,
                   const Tolerances &tolerances,
                   Tracer &tracer) noexcept;

}
