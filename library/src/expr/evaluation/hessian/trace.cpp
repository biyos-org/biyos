#include "expr/evaluation/hessian/trace.hpp"

#include "core/memory/slice.hpp"
#include "core/numbers.hpp"
#include "core/numeric/tolerances.hpp"
#include "core/numeric/zero.hpp"
#include "expr/evaluation/derivatives/partials.hpp"
#include "expr/evaluation/derivatives/value.hpp"
#include "expr/evaluation/hessian/bends.hpp"
#include "expr/evaluation/hessian/elements.hpp"
#include "expr/evaluation/hessian/pattern.hpp"
#include "expr/graph/node.hpp"
#include "expr/sparsity/reach.hpp"
#include "expr/tape/frame.hpp"
#include "expr/tape/layout.hpp"
#include "expr/tape/tape.hpp"

#include <algorithm>
#include <cmath>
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

constexpr std::size_t kSingle = 1;
constexpr std::uint32_t kConstant = (std::numeric_limits<std::uint32_t>::max)();
constexpr Real kNan = (std::numeric_limits<Real>::quiet_NaN)();

struct Bend
{
    Bending bending;
    Bends bends;
};

constexpr Bend kStraight{.bending = Bending::None, .bends = {.xx = 0.0, .xy = 0.0, .yy = 0.0}};

struct Visit
{
    const Instruction &instruction;
    const Frame &frame;
    std::span<Real> partials;
    std::uint32_t row;
};

struct Walk
{
    std::span<const Real> point;
    const Tolerances &tolerances;
    Tracer &tracer;
    std::size_t edges;
};

struct Chain
{
    Real adjoint;
    Real rest;
    Real slope;
};

void add(TraceSize &total, const TraceSize &size) noexcept
{
    total.moves += size.moves;
    total.edges += size.edges;
    total.curves += size.curves;
}

void remove(TraceSize &total, const TraceSize &size) noexcept
{
    total.moves -= size.moves;
    total.edges -= size.edges;
    total.curves -= size.curves;
}

void widen(TraceSize &longest, const TraceSize &size) noexcept
{
    longest.moves = (std::max)(longest.moves, size.moves);
    longest.edges = (std::max)(longest.edges, size.edges);
    longest.curves = (std::max)(longest.curves, size.curves);
}

TraceSize size_of(const Instruction &instruction) noexcept
{
    const std::size_t operands = instruction.second - instruction.first;
    switch (instruction.op)
    {
    case Operator::Constant:
    case Operator::Variable:
        return {.moves = 0, .edges = 0, .curves = 0};
    case Operator::Product:
    {
        const std::size_t pairs = (std::max)(operands, std::size_t{2}) - 1;
        return {.moves = pairs, .edges = 2 * pairs, .curves = 2 * pairs};
    }
    case Operator::Sum:
    case Operator::Max:
    case Operator::Min:
    case Operator::And:
    case Operator::Or:
    case Operator::If:
        return {.moves = 1, .edges = operands, .curves = 0};
    case Operator::Division:
    case Operator::Power:
    case Operator::Atan2:
    case Operator::LessEqual:
    case Operator::GreaterEqual:
    case Operator::Equal:
    case Operator::Less:
    case Operator::Greater:
    case Operator::NotEqual:
        return {.moves = 1, .edges = 2, .curves = 2};
    case Operator::Negation:
    case Operator::ConstantPower:
    case Operator::Exp:
    case Operator::Log:
    case Operator::Sqrt:
    case Operator::Sin:
    case Operator::Cos:
    case Operator::Tan:
    case Operator::Abs:
    case Operator::Asin:
    case Operator::Acos:
    case Operator::Atan:
    case Operator::Sinh:
    case Operator::Cosh:
    case Operator::Tanh:
    case Operator::Asinh:
    case Operator::Acosh:
    case Operator::Atanh:
    case Operator::Entropy:
    case Operator::SignPower:
    case Operator::Erf:
    case Operator::PiecewiseLinear:
    case Operator::Not:
        return {.moves = 1, .edges = 1, .curves = 1};
    }
    return {.moves = 0, .edges = 0, .curves = 0};
}

TraceSize size_of(const Block &block, std::size_t output) noexcept
{
    TraceSize size{.moves = 0, .edges = 0, .curves = 0};
    for (const Run run : slice(std::span(block.runs), block.starts, output))
    {
        for (std::uint32_t k = run.begin; k < run.end; ++k)
        {
            add(size, size_of(block.instructions[k]));
        }
    }
    return size;
}

std::vector<TraceSize> running_sizes(std::span<const Block> prepass)
{
    std::vector<TraceSize> sizes{{.moves = 0, .edges = 0, .curves = 0}};
    for (const Block &block : prepass)
    {
        for (std::size_t output = 0; output < block.outputs.size(); ++output)
        {
            TraceSize size = sizes.back();
            add(size, size_of(block, output));
            sizes.push_back(size);
        }
    }
    return sizes;
}

std::size_t widest_of(const Tape &tape) noexcept
{
    std::size_t widest = 0;
    for (Offset e = 0; e < tape.roots(); ++e)
    {
        widest = (std::max)(widest, variables_of(tape.pattern(), e).size());
    }
    return widest;
}

std::uint32_t occupant(std::uint32_t slot, const Walk &walk) noexcept
{
    return walk.tracer.occupants[slot];
}

void read(std::uint32_t row, Real slope, Walk &walk) noexcept
{
    if (row != kConstant)
    {
        const std::uint32_t last = walk.tracer.last[row];
        walk.tracer.trace.edges[walk.edges++] = {.slope = slope, .row = row, .last = last};
    }
}

std::uint32_t finish(std::uint32_t row,
                     MoveKind kind,
                     const Bend &bend,
                     bool undefined,
                     Walk &walk) noexcept
{
    Trace &trace = walk.tracer.trace;
    Move &move = trace.moves[trace.length];
    if (move.edges == walk.edges)
    {
        return kConstant;
    }
    std::uint32_t last = 0;
    for (std::size_t k = move.edges; k < walk.edges; ++k)
    {
        last = (std::max)(last, trace.edges[k].last);
    }
    walk.tracer.last[row] = last;
    move.bends = bend.bends;
    move.target = row;
    move.bending = bend.bending;
    move.kind = kind;
    move.undefined = undefined;
    ++trace.length;
    trace.moves[trace.length].edges = walk.edges;
    return row;
}

std::uint32_t finish(const Visit &visit, MoveKind kind, const Bend &bend, Walk &walk) noexcept
{
    return finish(visit.row, kind, bend, std::isnan(visit.frame.result[0]), walk);
}

void read_sum(const Visit &visit, Walk &walk) noexcept
{
    const std::span<const std::uint32_t> terms = listed(visit.instruction, visit.frame.operands);
    const std::span<const Real> weights =
        visit.frame.weights.subspan(place(visit.instruction.payload) + 1, terms.size());
    for (std::size_t k = 0; k < terms.size(); ++k)
    {
        read(occupant(terms[k], walk), visit.partials[0] * weights[k], walk);
    }
}

void read_chosen(const Visit &visit, Walk &walk) noexcept
{
    const std::span<const std::uint32_t> operands = listed(visit.instruction, visit.frame.operands);
    const Real partial = visit.partials[0];
    if (!std::isnan(partial))
    {
        read(occupant(operands[chosen(partial)], walk), 1.0, walk);
        return;
    }
    for (const std::uint32_t operand : operands)
    {
        read(occupant(operand, walk), partial, walk);
    }
}

void read_listed(const Visit &visit, Walk &walk) noexcept
{
    const std::span<const std::uint32_t> operands = listed(visit.instruction, visit.frame.operands);
    for (std::size_t k = 0; k < operands.size(); ++k)
    {
        read(occupant(operands[k], walk), visit.partials[k], walk);
    }
}

void read_pair(const Visit &visit, Walk &walk) noexcept
{
    read(occupant(visit.instruction.first, walk), visit.partials[0], walk);
    read(occupant(visit.instruction.second, walk), visit.partials[1], walk);
}

Bend bend_unary(const Visit &visit, const Walk &walk) noexcept
{
    if (occupant(visit.instruction.first, walk) == kConstant)
    {
        return kStraight;
    }
    return {
        .bending = Bending::Full,
        .bends = bends_of(visit.instruction, visit.frame, visit.partials),
    };
}

Bend alone(Real bend) noexcept
{
    return {.bending = Bending::Full, .bends = {.xx = bend, .xy = 0.0, .yy = 0.0}};
}

Bend bend_quotient(const Visit &visit, const Walk &walk) noexcept
{
    if (occupant(visit.instruction.second, walk) == kConstant)
    {
        return kStraight;
    }
    const Bends bends = bends_of(visit.instruction, visit.frame, visit.partials);
    if (occupant(visit.instruction.first, walk) == kConstant)
    {
        return alone(bends.yy);
    }
    return {.bending = Bending::Quotient, .bends = bends};
}

Bend bend_pair(const Visit &visit, const Walk &walk) noexcept
{
    const bool first = occupant(visit.instruction.first, walk) != kConstant;
    const bool second = occupant(visit.instruction.second, walk) != kConstant;
    if (!first && !second)
    {
        return kStraight;
    }
    const Bends bends = bends_of(visit.instruction, visit.frame, visit.partials);
    if (first && second)
    {
        return {.bending = Bending::Full, .bends = bends};
    }
    return alone(first ? bends.xx : bends.yy);
}

std::uint32_t multiply(const Visit &visit, Walk &walk) noexcept
{
    const std::span<const std::uint32_t> factors = listed(visit.instruction, visit.frame.operands);
    const bool undefined = std::isnan(visit.frame.result[0]);
    const Real unit = undefined ? kNan : 1.0;
    Real scale = unit * constant_of(visit.instruction);
    Real value = scale * visit.frame.slots[factors.front()];
    std::uint32_t row = occupant(factors.front(), walk);
    for (std::size_t k = 1; k < factors.size(); ++k)
    {
        const Real factor = visit.frame.slots[factors[k]];
        const std::uint32_t other = occupant(factors[k], walk);
        const bool both = row != kConstant && other != kConstant;
        const Bend bend{
            .bending = both ? Bending::Cross : Bending::None,
            .bends = {.xx = 0.0, .xy = scale, .yy = 0.0},
        };
        read(row, scale * factor, walk);
        read(other, value, walk);
        const bool last = k + 1 == factors.size();
        row = finish(last ? visit.row : walk.tracer.rows.chained,
                     MoveKind::Strict,
                     bend,
                     undefined,
                     walk);
        value *= factor;
        scale = unit;
    }
    return row;
}

std::uint32_t record(const Visit &visit, Walk &walk) noexcept
{
    const Instruction &instruction = visit.instruction;
    switch (instruction.op)
    {
    case Operator::Constant:
        return kConstant;
    case Operator::Variable:
        return walk.tracer.places[place(instruction.payload)];
    case Operator::Product:
        read_listed(visit, walk);
        return finish(visit, MoveKind::Strict, kStraight, walk);
    case Operator::Sum:
        read_sum(visit, walk);
        return finish(visit, MoveKind::Loose, kStraight, walk);
    case Operator::Max:
    case Operator::Min:
    case Operator::If:
        read_chosen(visit, walk);
        return finish(visit, MoveKind::Loose, kStraight, walk);
    case Operator::And:
    case Operator::Or:
        read_listed(visit, walk);
        return finish(visit, MoveKind::Still, kStraight, walk);
    case Operator::LessEqual:
    case Operator::GreaterEqual:
    case Operator::Equal:
    case Operator::Less:
    case Operator::Greater:
    case Operator::NotEqual:
        read_pair(visit, walk);
        return finish(visit, MoveKind::Still, kStraight, walk);
    case Operator::Not:
        read(occupant(instruction.first, walk), visit.partials[0], walk);
        return finish(visit, MoveKind::Still, kStraight, walk);
    case Operator::Division:
        read_pair(visit, walk);
        return finish(visit, MoveKind::Strict, bend_quotient(visit, walk), walk);
    case Operator::Power:
    case Operator::Atan2:
        read_pair(visit, walk);
        return finish(visit, MoveKind::Strict, bend_pair(visit, walk), walk);
    case Operator::Negation:
    case Operator::Abs:
    case Operator::PiecewiseLinear:
        read(occupant(instruction.first, walk), visit.partials[0], walk);
        return finish(visit, MoveKind::Strict, kStraight, walk);
    case Operator::ConstantPower:
    case Operator::Exp:
    case Operator::Log:
    case Operator::Sqrt:
    case Operator::Sin:
    case Operator::Cos:
    case Operator::Tan:
    case Operator::Asin:
    case Operator::Acos:
    case Operator::Atan:
    case Operator::Sinh:
    case Operator::Cosh:
    case Operator::Tanh:
    case Operator::Asinh:
    case Operator::Acosh:
    case Operator::Atanh:
    case Operator::Entropy:
    case Operator::SignPower:
    case Operator::Erf:
        read(occupant(instruction.first, walk), visit.partials[0], walk);
        return finish(visit, MoveKind::Strict, bend_unary(visit, walk), walk);
    }
    return kConstant;
}

std::uint32_t enter(const Visit &visit, Walk &walk) noexcept
{
    const Instruction &instruction = visit.instruction;
    evaluate(instruction, visit.frame);
    if (instruction.op == Operator::Product && instruction.second - instruction.first > 1)
    {
        return multiply(visit, walk);
    }
    partials_of(instruction, visit.frame, visit.partials);
    return record(visit, walk);
}

Frame frame_of(const Block &block, const Walk &walk) noexcept
{
    Workspace &workspace = walk.tracer.workspace;
    return {
        .point = walk.point,
        .operands = block.operands,
        .weights = block.weights,
        .slots = workspace.slots,
        .result = workspace.result,
        .spare = workspace.spare,
        .lanes = kSingle,
        .tolerances = walk.tolerances,
    };
}

void load(const Block &block, std::size_t output, Tracer &tracer) noexcept
{
    for (const Run run : slice(std::span(block.reads), block.read_starts, output))
    {
        for (std::uint32_t k = run.begin; k < run.end; ++k)
        {
            const std::size_t position = to_size(block.loads[k]);
            tracer.workspace.slots[k] = tracer.workspace.shared[position];
            tracer.occupants[k] = tracer.pinned[position];
        }
    }
}

void walk_block(const Block &block, std::size_t output, std::uint32_t into, Walk &walk) noexcept
{
    Tracer &tracer = walk.tracer;
    load(block, output, tracer);
    const Frame frame = frame_of(block, walk);
    const std::span<Real> partials = region(block, std::span(tracer.workspace.partials), kSingle);
    const std::uint32_t slot = block.outputs[output];
    for (const Run run : slice(std::span(block.runs), block.starts, output))
    {
        for (std::uint32_t k = run.begin; k < run.end; ++k)
        {
            const Instruction &instruction = block.instructions[k];
            const std::uint32_t target = instruction.target;
            const Visit visit{
                .instruction = instruction,
                .frame = frame,
                .partials =
                    partials.subspan(block.places[k], block.places[k + 1] - block.places[k]),
                .row = target == slot ? into : tracer.rows.slots + target,
            };
            tracer.occupants[target] = enter(visit, walk);
            keep(instruction, frame);
        }
    }
}

void rise(const Tape &tape, Offset element, Walk &walk) noexcept
{
    Tracer &tracer = walk.tracer;
    const std::span<const Block> prepass = tape.blocks().first(to_size(tape.prepass()));
    for (const Range range : tape.route(element))
    {
        for (Offset position = range.begin; position < range.end; ++position)
        {
            const Block &block = block_of(prepass, position);
            const std::size_t output = to_size(position - block.begin);
            const std::uint32_t slot = block.outputs[output];
            const std::size_t k = to_size(position);
            walk_block(block, output, tracer.rows.pinned + static_cast<std::uint32_t>(k), walk);
            tracer.workspace.shared[k] = tracer.workspace.slots[slot];
            tracer.pinned[k] = tracer.occupants[slot];
        }
    }
}

void settle(Move &move, Real adjoint) noexcept
{
    const bool lost = move.undefined || !std::isfinite(adjoint);
    const bool hidden = is_zero(adjoint);
    move.adjoint = adjoint;
    move.undefined = lost && !hidden && move.kind != MoveKind::Loose;
    if (move.undefined || hidden)
    {
        move.bending = Bending::None;
    }
}

bool finite(const Bends &bends) noexcept
{
    return std::isfinite(bends.xx) && std::isfinite(bends.xy) && std::isfinite(bends.yy);
}

void follow(Move &move, std::span<const Edge> edges, Tracer &tracer, Chain &chain) noexcept
{
    const Real adjoint = std::exchange(tracer.adjoints[move.target], 0.0);
    if (move.target == tracer.rows.chained)
    {
        chain.rest *= chain.slope;
        move.bends.xy *= chain.rest;
    }
    else
    {
        chain.adjoint = adjoint;
        chain.rest = 1.0;
    }
    chain.slope = edges.front().slope;
}

void descend(Tracer &tracer) noexcept
{
    Trace &trace = tracer.trace;
    std::size_t curves = 0;
    bool regular = true;
    Chain chain{.adjoint = 0.0, .rest = 1.0, .slope = 1.0};
    for (std::size_t m = trace.length; m > 0; --m)
    {
        Move &move = trace.moves[m - 1];
        const std::span<const Edge> edges = edges_of(trace, m - 1);
        follow(move, edges, tracer, chain);
        move.flows = std::exchange(tracer.flows[move.target], std::uint8_t{0}) != 0;
        settle(move, chain.adjoint);
        const bool bent = move.bending != Bending::None;
        const bool flows = move.flows || move.undefined || bent;
        move.curves = curves;
        curves += bent ? edges.size() : 0;
        regular = regular && !move.undefined && (!bent || finite(move.bends));
        for (const Edge &edge : edges)
        {
            tracer.adjoints[edge.row] += scaled(chain.adjoint, chain.rest * edge.slope);
            tracer.flows[edge.row] |= static_cast<std::uint8_t>(flows);
            regular = regular && (!move.flows || std::isfinite(edge.slope));
        }
    }
    trace.finite = regular;
}

void start(std::span<const Index> variables, Tracer &tracer) noexcept
{
    for (std::size_t k = 0; k < variables.size(); ++k)
    {
        const auto row = static_cast<std::uint32_t>(k);
        tracer.places[to_size(variables[k])] = row;
        tracer.last[k] = row;
        tracer.adjoints[k] = 0.0;
        tracer.flows[k] = 0;
    }
    tracer.trace.length = 0;
    tracer.trace.variables = variables.size();
}

}

Tracer::Tracer(const Tape &tape, TraceSize longest)
    : workspace(tape), trace{
                           .moves = std::vector<Move>(longest.moves + 1),
                           .edges = std::vector<Edge>(longest.edges),
                           .length = 0,
                           .variables = 0,
                           .rows = 0,
                           .finite = true,
                       }
{
    const std::size_t widest = widest_of(tape);
    const std::size_t chained = widest + tape.width();
    trace.rows = narrow(chained + 1 + to_size(tape.pinned()));
    rows = {
        .slots = narrow(widest),
        .chained = narrow(chained),
        .pinned = narrow(chained + 1),
    };
    places.assign(to_size(tape.variables()), 0);
    occupants.assign(tape.width(), kConstant);
    pinned.assign(to_size(tape.pinned()), kConstant);
    last.assign(trace.rows, 0);
    adjoints.assign(trace.rows, 0.0);
    flows.assign(trace.rows, 0);
}

TraceSize longest_of(const Tape &tape)
{
    const std::span<const Block> prepass = tape.blocks().first(to_size(tape.prepass()));
    const std::span<const Block> partition = tape.blocks().subspan(prepass.size());
    const std::vector<TraceSize> running = running_sizes(prepass);
    TraceSize longest{.moves = 0, .edges = 0, .curves = 0};
    for (Offset e = 0; e < tape.roots(); ++e)
    {
        const Block &block = block_of(partition, e);
        TraceSize size = size_of(block, to_size(e - block.begin));
        for (const Range range : tape.route(e))
        {
            add(size, running[to_size(range.end)]);
            remove(size, running[to_size(range.begin)]);
        }
        widen(longest, size);
    }
    return longest;
}

void trace_element(const Tape &tape,
                   Offset element,
                   std::span<const Real> point,
                   const Tolerances &tolerances,
                   Tracer &tracer) noexcept
{
    start(variables_of(tape.pattern(), element), tracer);
    Walk walk{.point = point, .tolerances = tolerances, .tracer = tracer, .edges = 0};
    rise(tape, element, walk);
    const std::span<const Block> partition = tape.blocks().subspan(to_size(tape.prepass()));
    const Block &block = block_of(partition, element);
    const std::size_t output = to_size(element - block.begin);
    const std::uint32_t slot = block.outputs[output];
    walk_block(block, output, tracer.rows.slots + slot, walk);
    if (tracer.occupants[slot] != kConstant)
    {
        tracer.adjoints[tracer.occupants[slot]] = 1.0;
    }
    descend(tracer);
}

}
