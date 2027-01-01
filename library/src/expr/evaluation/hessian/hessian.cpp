#include "expr/evaluation/hessian/hessian.hpp"

#include "core/env/error.hpp"
#include "core/env/pool.hpp"
#include "core/events/event.hpp"
#include "core/events/stream.hpp"
#include "core/memory/resize.hpp"
#include "core/memory/slice.hpp"
#include "core/numbers.hpp"
#include "core/numeric/tolerances.hpp"
#include "core/numeric/zero.hpp"
#include "core/text/text.hpp"
#include "core/timing/timer.hpp"
#include "expr/evaluation/derivatives/value.hpp"
#include "expr/evaluation/hessian/coloring.hpp"
#include "expr/evaluation/hessian/elements.hpp"
#include "expr/evaluation/hessian/motion.hpp"
#include "expr/evaluation/hessian/pattern.hpp"
#include "expr/evaluation/hessian/pushing/lists.hpp"
#include "expr/evaluation/hessian/pushing/push.hpp"
#include "expr/evaluation/hessian/trace.hpp"
#include "expr/evaluation/hessian/work.hpp"
#include "expr/graph/graph.hpp"
#include "expr/sparsity/reach.hpp"
#include "expr/tape/frame.hpp"
#include "expr/tape/tape.hpp"

#include <algorithm>
#include <cstddef>
#include <iterator>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace biyos
{

namespace
{

constexpr Offset kGrain = 64;
constexpr Offset kDense = -1;

[[noreturn]] void refuse(std::string object, std::string reason)
{
    throw Error(ErrorKind::InvalidArgument, std::move(object), std::move(reason));
}

void check_size(std::string_view object,
                std::size_t given,
                std::size_t wanted,
                std::string_view name)
{
    if (given != wanted)
    {
        refuse(std::string(object),
               "size " + text_of(given) + ", not " + std::string(name) + " " + text_of(wanted));
    }
}

bool large(std::size_t size) noexcept
{
    return size > kLanes;
}

bool any_large(const Pattern &pattern) noexcept
{
    for (std::size_t e = 0; e + 1 < pattern.starts.size(); ++e)
    {
        if (large(to_size(pattern.starts[e + 1] - pattern.starts[e])))
        {
            return true;
        }
    }
    return false;
}

std::vector<Offset> lengths_of(const Tape &tape)
{
    std::vector<Offset> lengths(to_size(tape.roots()));
    for (Offset e = 0; e < tape.roots(); ++e)
    {
        lengths[to_size(e)] = tape.length(e);
    }
    return lengths;
}

std::vector<Offset> split_rows(const Elements &elements)
{
    std::vector<Offset> rows;
    for (std::size_t e = 1; e < elements.roots.size(); ++e)
    {
        const Offset row = elements.roots[e];
        if (row == elements.roots[e - 1] && (rows.empty() || rows.back() != row))
        {
            rows.push_back(row);
        }
    }
    return rows;
}

std::vector<Offset> row_lengths(const Graph &graph,
                                std::span<const Offset> roots,
                                const Elements &elements,
                                Offset budget)
{
    const std::vector<Offset> rows = split_rows(elements);
    std::vector<Offset> nodes;
    for (const Offset row : rows)
    {
        nodes.push_back(roots[to_size(row)]);
    }
    const Tape tape(graph, nodes, budget);
    std::vector<Offset> lengths(roots.size(), 0);
    for (std::size_t k = 0; k < rows.size(); ++k)
    {
        lengths[to_size(rows[k])] = tape.length(to_offset(k));
    }
    return lengths;
}

Tape tape_of(const Graph &graph,
             std::span<const Offset> roots,
             Elements &elements,
             Offset budget,
             Timing timing)
{
    Tape tape(graph, elements.nodes, budget);
    if (std::ranges::adjacent_find(elements.roots) == elements.roots.end())
    {
        return tape;
    }
    const Timer timer(timing.stream, timing.tree, "expr", "merge");
    const std::vector<Offset> members = lengths_of(tape);
    const std::vector<Offset> rows = row_lengths(graph, roots, elements, budget);
    const Lengths lengths{.elements = members, .rows = rows};
    std::optional<Elements> merged = merged_of(elements, tape.pattern(), lengths, roots);
    if (!merged)
    {
        return tape;
    }
    elements = *std::move(merged);
    return {graph, elements.nodes, budget};
}

Offset limit_of(const Elements &elements, Offset e, std::size_t size) noexcept
{
    return elements.merged[to_size(e)] ? cells_of(size) : kUnlimited;
}

std::vector<Shape> shapes_of(const Tape &tape, const Elements &elements, Timing timing)
{
    const Pattern &pattern = tape.pattern();
    if (!any_large(pattern))
    {
        return {};
    }
    const Timer timer(timing.stream, timing.tree, "expr", "pattern");
    Pusher pusher(tape);
    std::vector<Shape> shapes(to_size(tape.roots()));
    for (Offset e = 0; e < tape.roots(); ++e)
    {
        const std::size_t size = variables_of(pattern, e).size();
        if (large(size))
        {
            shapes[to_size(e)] = pusher.shape(e, limit_of(elements, e, size));
        }
    }
    return shapes;
}

void add_exact(std::span<const Entry> entries, Blocks &blocks)
{
    std::ranges::copy(entries, std::back_inserter(blocks.entries));
    blocks.starts.push_back(to_offset(blocks.entries.size()));
}

Blocks blocks_of(const Pattern &pattern, std::span<const Shape> shapes)
{
    if (shapes.empty())
    {
        return dense_of(pattern);
    }
    Blocks blocks{.starts = {0}, .entries = {}};
    for (std::size_t e = 0; e < shapes.size(); ++e)
    {
        const std::size_t size = variables_of(pattern, to_offset(e)).size();
        if (large(size) && !shapes[e].cut)
        {
            add_exact(shapes[e].entries, blocks);
        }
        else
        {
            add_dense(size, blocks);
        }
    }
    return blocks;
}

std::string name_of(Method method)
{
    switch (method)
    {
    case Method::Dense:
        return "dense";
    case Method::Coloring:
        return "coloring";
    case Method::Pushing:
        return "pushing";
    }
    return {};
}

void describe(Event &event, Offset e, Method method, const Choice &choice)
{
    const std::string name = name_of(method);
    event.module = "expr";
    event.text = "element " + text_of(e) + " takes " + name;
    event.fields.push_back(Field{.name = "element", .value = text_of(e)});
    event.fields.push_back(Field{.name = "method", .value = name});
    event.fields.push_back(Field{.name = "pushes", .value = text_of(choice.pushes)});
    event.fields.push_back(Field{.name = "sweeps", .value = text_of(sweeps_of(choice.directions))});
    event.fields.push_back(Field{.name = "length", .value = text_of(choice.length)});
}

void announce(Stream stream, Offset e, Method method, const Choice &choice) noexcept
{
    const auto fill = [&](Event &event) { describe(event, e, method, choice); };
    stream.emit(EventKind::Message, EventLevel::Debug, fill);
}

std::vector<Offset> chunks_of(const Pattern &pattern)
{
    std::vector<Offset> chunks{0};
    const auto elements = to_offset(pattern.starts.size() - 1);
    for (Offset e = 0; e < elements; ++e)
    {
        if (pattern.starts[to_size(e) + 1] - pattern.starts[to_size(chunks.back())] >= kGrain)
        {
            chunks.push_back(e + 1);
        }
    }
    if (chunks.back() != elements)
    {
        chunks.push_back(elements);
    }
    return chunks;
}

Mover mover_of(const Tape &tape, TraceSize longest, std::span<const std::size_t> widths)
{
    Mover mover{.tracer = Tracer(tape, longest), .motions = {}};
    for (const std::size_t width : widths)
    {
        mover.motions.emplace_back(mover.tracer.trace, longest, width);
    }
    return mover;
}

template <typename Place>
void gather(std::span<const Real> parts,
            std::span<const Place> places,
            std::span<Real> out) noexcept
{
    for (std::size_t k = 0; k < places.size(); ++k)
    {
        out[to_size(places[k])] += parts[k];
    }
}

}

Hessian::Hessian(const Graph &graph,
                 std::span<const Offset> roots,
                 std::span<const Entry> declared,
                 Timing timing,
                 std::size_t lanes,
                 Offset budget)
    : roots_(roots.size()), elements_(elements_of(graph, roots)),
      tape_(tape_of(graph, roots, elements_, budget, timing)),
      shapes_(shapes_of(tape_, elements_, timing)), blocks_(blocks_of(tape_.pattern(), shapes_)),
      lower_(lower_of(tape_.pattern(), blocks_, declared)),
      map_(map_of(lower_, tape_.pattern(), blocks_, declared)), longest_(longest_of(tape_))
{
    color(timing);
    const std::vector<std::size_t> widths = widths_of(lanes_of(lanes));
    std::vector<bool> used(widths.size(), false);
    used.front() = true;
    for (Offset e = 0; e < tape_.roots(); ++e)
    {
        classes_.push_back(class_of(widths, directions(e)));
        used[classes_.back()] = true;
    }
    std::vector<std::size_t> places(widths.size(), 0);
    for (std::size_t c = 0; c < widths.size(); ++c)
    {
        if (used[c])
        {
            places[c] = widths_.size();
            widths_.push_back(widths[c]);
        }
    }
    for (std::size_t &c : classes_)
    {
        c = places[c];
    }
    movers_.push_back(mover_of(tape_, longest_, widths_));
    spaces_.push_back(space_of(tape_, eliminations_));
    chunks_ = chunks_of(tape_.pattern());
    scales_.assign(to_size(tape_.roots()), 0.0);
    parts_.assign((std::max)(map_.blocks.size(), tape_.pattern().variables.size()), 0.0);
}

void Hessian::color(Timing timing)
{
    places_.assign(to_size(tape_.roots()), kDense);
    pushed_.assign(to_size(tape_.roots()), kDense);
    std::vector<Shape> shapes = std::exchange(shapes_, {});
    if (shapes.empty())
    {
        return;
    }
    const Timer timer(timing.stream, timing.tree, "expr", "coloring");
    for (Offset e = 0; e < tape_.roots(); ++e)
    {
        if (large(variables_of(tape_.pattern(), e).size()))
        {
            choose(e, std::move(shapes[to_size(e)]), timing.stream);
        }
    }
}

void Hessian::choose(Offset e, Shape shape, Stream stream)
{
    const std::size_t size = variables_of(tape_.pattern(), e).size();
    const std::span<const Entry> entries = entries_of(blocks_, e);
    const Offset length = tape_.length(e);
    Choice choice{
        .pushes = shape.pushes,
        .directions = size,
        .length = length,
        .sweep = Method::Dense,
    };
    if (shape.cut)
    {
        announce(stream, e, Method::Dense, choice);
        return;
    }
    std::optional<Coloring> coloring;
    if (coloring_pays(star_work(entries, size), choice))
    {
        coloring = star_coloring(entries, size);
        choice.directions = to_size(coloring->directions);
        choice.sweep = Method::Coloring;
    }
    const Method method = method_of(choice);
    announce(stream, e, method, choice);
    switch (method)
    {
    case Method::Dense:
        return;
    case Method::Coloring:
        places_[to_size(e)] = to_offset(colorings_.size());
        colorings_.push_back(*std::move(coloring));
        return;
    case Method::Pushing:
        pushed_[to_size(e)] = to_offset(eliminations_.size());
        eliminations_.push_back(elimination_of(e, std::move(shape)));
        return;
    }
}

std::size_t Hessian::directions(Offset e) const noexcept
{
    if (pushed(e))
    {
        return 0;
    }
    const Offset place = places_[to_size(e)];
    return place == kDense ? variables_of(tape_.pattern(), e).size()
                           : to_size(colorings_[to_size(place)].directions);
}

bool Hessian::colored(Offset element) const noexcept
{
    return places_[to_size(element)] != kDense;
}

bool Hessian::pushed(Offset element) const noexcept
{
    return pushed_[to_size(element)] != kDense;
}

bool Hessian::merged(Offset element) const noexcept
{
    return elements_.merged[to_size(element)];
}

const Lower &Hessian::pattern() const noexcept
{
    return lower_;
}

void Hessian::widen(Index columns)
{
    const std::size_t wanted = to_size(columns) + 1;
    lower_.starts.resize((std::max)(lower_.starts.size(), wanted), lower_.starts.back());
}

std::span<const Offset> Hessian::declared() const noexcept
{
    return map_.declared;
}

void Hessian::check(std::span<const Real> point, std::span<const Real> weights) const
{
    if (point.size() < to_size(tape_.variables()))
    {
        refuse("point",
               "size " + text_of(point.size()) + " does not cover variable " +
                   text_of(tape_.variables() - 1));
    }
    check_size("weights", weights.size(), roots_, "the root count");
}

void Hessian::fit(std::size_t threads)
{
    resize(movers_, threads, [&] { return mover_of(tape_, longest_, widths_); });
    resize(spaces_, threads, [&] { return space_of(tape_, eliminations_); });
}

void Hessian::weigh(std::span<const Real> weights) noexcept
{
    for (std::size_t k = 0; k < scales_.size(); ++k)
    {
        scales_[k] = weights[to_size(elements_.roots[k])] * elements_.weights[k];
    }
}

void Hessian::write_block(Offset e, Mover &mover) noexcept
{
    const Trace &trace = mover.tracer.trace;
    Motion &motion = mover.motions[classes_[to_size(e)]];
    const std::size_t end = directions(e);
    for (std::size_t first = 0; first < end; first += motion.lanes)
    {
        if (colored(e))
        {
            write_colors(e, first, trace, motion);
        }
        else
        {
            write_columns(e, first, trace, motion);
        }
    }
}

void Hessian::write_columns(Offset e,
                            std::size_t first,
                            const Trace &trace,
                            Motion &motion) noexcept
{
    const std::size_t end = (std::min)(first + motion.lanes, trace.variables);
    for (std::size_t column = first; column < end; ++column)
    {
        seed_tangent(column, column - first, 1.0, motion);
    }
    move_tangents(trace, first, motion);
    const Real scale = scales_[to_size(e)];
    const std::span<const Entry> entries = entries_of(blocks_, e);
    const std::span<Real> parts = slice(std::span(parts_), map_.starts, to_size(e));
    const auto begin = std::ranges::lower_bound(entries, to_index(first), {}, &Entry::column);
    for (auto k = static_cast<std::size_t>(begin - entries.begin());
         k < entries.size() && to_size(entries[k].column) < end;
         ++k)
    {
        const std::size_t lane = to_size(entries[k].column) - first;
        parts[k] = scale * motion.adjoints[to_size(entries[k].row) * motion.stride + lane];
    }
}

void Hessian::write_colors(Offset e, std::size_t first, const Trace &trace, Motion &motion) noexcept
{
    const Coloring &coloring = colorings_[to_size(places_[to_size(e)])];
    const std::size_t end = first + motion.lanes;
    for (std::size_t k = 0; k < trace.variables; ++k)
    {
        const std::size_t color = to_size(coloring.colors[k]);
        if (color >= first && color < end)
        {
            seed_tangent(k, color - first, 1.0, motion);
        }
    }
    move_tangents(trace, 0, motion);
    const Real scale = scales_[to_size(e)];
    const std::span<Real> parts = slice(std::span(parts_), map_.starts, to_size(e));
    auto read = std::ranges::lower_bound(coloring.reads, to_index(first), {}, &Read::color);
    for (; read != coloring.reads.end() && to_size(read->color) < end; ++read)
    {
        const std::size_t lane = to_size(read->color) - first;
        const std::size_t place = to_size(read->row) * motion.stride + lane;
        parts[to_size(read->part)] = scale * motion.adjoints[place];
    }
}

void Hessian::write_product(Offset e, std::span<const Real> direction, Mover &mover) noexcept
{
    const std::span<const Index> variables = variables_of(tape_.pattern(), e);
    const std::span<Real> parts = slice(std::span(parts_), tape_.pattern().starts, to_size(e));
    Motion &motion = mover.motions.front();
    for (std::size_t k = 0; k < variables.size(); ++k)
    {
        seed_tangent(k, 0, direction[to_size(variables[k])], motion);
    }
    move_tangents(mover.tracer.trace, 0, motion);
    for (std::size_t k = 0; k < variables.size(); ++k)
    {
        parts[k] = scales_[to_size(e)] * motion.adjoints[k * motion.stride];
    }
}

void Hessian::fill_blocks(std::size_t chunk,
                          std::size_t worker,
                          std::span<const Real> point,
                          const Tolerances &tolerances) noexcept
{
    for (Offset e = chunks_[chunk]; e < chunks_[chunk + 1]; ++e)
    {
        if (directions(e) == 0)
        {
            continue;
        }
        if (is_zero(scales_[to_size(e)]))
        {
            std::ranges::fill(slice(std::span(parts_), map_.starts, to_size(e)), 0.0);
            continue;
        }
        trace_element(tape_, e, point, tolerances, movers_[worker].tracer);
        write_block(e, movers_[worker]);
    }
}

void Hessian::fill_pushed(std::size_t k,
                          std::size_t worker,
                          std::span<const Real> point,
                          const Tolerances &tolerances) noexcept
{
    const Elimination &elimination = eliminations_[k];
    const Real scale = scales_[to_size(elimination.element)];
    const std::span<Real> parts =
        slice(std::span(parts_), map_.starts, to_size(elimination.element));
    if (is_zero(scale))
    {
        std::ranges::fill(parts, 0.0);
        return;
    }
    Workspace &workspace = movers_[worker].tracer.workspace;
    push(tape_, elimination, point, tolerances, workspace, spaces_[worker], parts);
    for (Real &part : parts)
    {
        part *= scale;
    }
}

void Hessian::push_elements(std::span<const Real> point,
                            const Tolerances &tolerances,
                            Pool &pool,
                            Timing timing)
{
    if (eliminations_.empty())
    {
        return;
    }
    const Timer timer(timing.stream, timing.tree, "expr", "pushing");
    auto pushing = [&](auto k, auto worker) noexcept { fill_pushed(k, worker, point, tolerances); };
    pool.run(movers_.size(), eliminations_.size(), pushing);
}

struct Hessian::Products
{
    Hessian &hessian;
    std::span<const Real> point;
    std::span<const Real> direction;
    const Tolerances &tolerances;

    void operator()(std::size_t chunk, std::size_t worker) const noexcept
    {
        hessian.fill_products(chunk, worker, point, direction, tolerances);
    }
};

void Hessian::fill_products(std::size_t chunk,
                            std::size_t worker,
                            std::span<const Real> point,
                            std::span<const Real> direction,
                            const Tolerances &tolerances) noexcept
{
    const Pattern &pattern = tape_.pattern();
    for (Offset e = chunks_[chunk]; e < chunks_[chunk + 1]; ++e)
    {
        if (is_zero(scales_[to_size(e)]))
        {
            std::ranges::fill(slice(std::span(parts_), pattern.starts, to_size(e)), 0.0);
            continue;
        }
        trace_element(tape_, e, point, tolerances, movers_[worker].tracer);
        write_product(e, direction, movers_[worker]);
    }
}

void Hessian::values(std::span<const Real> point,
                     std::span<const Real> weights,
                     const Tolerances &tolerances,
                     std::span<Real> out,
                     Pool &pool,
                     Timing timing)
{
    check(point, weights);
    check_size("out", out.size(), lower_.rows.size(), "the pattern size");
    const std::span<const Real> used = point.first(to_size(tape_.variables()));
    weigh(weights);
    auto fill = [&](auto chunk, auto worker) noexcept
    { fill_blocks(chunk, worker, used, tolerances); };
    pool.run(movers_.size(), chunks_.size() - 1, fill);
    push_elements(used, tolerances, pool, timing);
    std::ranges::fill(out, 0.0);
    gather(std::span<const Real>(parts_), std::span<const Offset>(map_.blocks), out);
}

void Hessian::product(std::span<const Real> point,
                      std::span<const Real> weights,
                      std::span<const Real> direction,
                      const Tolerances &tolerances,
                      std::span<Real> out,
                      Pool &pool)
{
    check(point, weights);
    check_size("direction", direction.size(), point.size(), "the point size");
    check_size("out", out.size(), point.size(), "the point size");
    const std::span<const Real> used = point.first(to_size(tape_.variables()));
    weigh(weights);
    Products task{.hessian = *this,
                  .point = used,
                  .direction = direction,
                  .tolerances = tolerances};
    pool.run(movers_.size(), chunks_.size() - 1, task);
    std::ranges::fill(out, 0.0);
    const std::span<const Index> variables = tape_.pattern().variables;
    gather(std::span<const Real>(parts_), variables, out);
}

}
