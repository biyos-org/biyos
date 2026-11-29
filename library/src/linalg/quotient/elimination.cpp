#include "linalg/quotient/elimination.hpp"

#include "core/env/error.hpp"
#include "core/numbers.hpp"
#include "linalg/quotient/graph.hpp"
#include "linalg/quotient/twins.hpp"
#include "linalg/sparse/pattern.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <span>

namespace biyos::linalg::quotient
{

namespace
{

constexpr Index kNone = -1;
constexpr double kDenseScale = 100.0;

Index dense_of(Index size)
{
    return static_cast<Index>(std::sqrt(kDenseScale * size));
}

}

void Elimination::prepare(Index size, Offset entries)
{
    if (size < 0 || entries < size)
    {
        throw Error(ErrorKind::Internal, "minimum degree", "cannot hold a graph of that size");
    }
    graph_.prepare(size, entries);
    queue_.prepare(size);
    twins_.prepare(size);
    inside_.prepare(size);
    scanned_.prepare(size);
    weight_.assign(to_size(size), 0);
    degree_.assign(to_size(size), 0);
    external_.assign(to_size(size), 0);
    next_.assign(to_size(size), kNone);
    last_.assign(to_size(size), kNone);
    size_ = size;
    entries_ = entries;
}

void Elimination::run(const Pattern &pattern, std::span<Index> order)
{
    check(pattern, order);
    order_ = order;
    start(pattern);
    while (!queue_.empty())
    {
        eliminate(queue_.pop());
    }
    finish();
}

void Elimination::check(const Pattern &pattern, std::span<Index> order) const
{
    if (pattern.size() != size_ || pattern.entries() > entries_ || order.size() != to_size(size_))
    {
        throw Error(ErrorKind::Internal, "minimum degree", "was not prepared for the graph");
    }
}

void Elimination::start(const Pattern &pattern)
{
    graph_.load(pattern, dense_of(size_));
    emitted_ = 0;
    left_ = 0;
    for (Index i = 0; i < size_; ++i)
    {
        weight_[to_size(i)] = 1;
        next_[to_size(i)] = kNone;
        last_[to_size(i)] = i;
        if (graph_.state(i) == State::Variable)
        {
            degree_[to_size(i)] = graph_.adjacent(i);
            queue_.push(i, degree_[to_size(i)]);
            ++left_;
        }
    }
}

void Elimination::eliminate(Index pivot)
{
    emit(pivot);
    left_ -= weight_[to_size(pivot)];
    form(pivot);
    measure(pivot);
    for (const Index node : graph_.list(pivot))
    {
        refresh(pivot, node);
    }
    for (const Merge merged : twins_.find(graph_, graph_.list(pivot)))
    {
        merge(merged);
    }
    prune(pivot);
}

void Elimination::emit(Index pivot)
{
    for (Index node = pivot; node != kNone; node = next_[to_size(node)])
    {
        order_[to_size(emitted_)] = node;
        ++emitted_;
    }
}

void Elimination::form(Index pivot)
{
    const std::span<Index> into = graph_.open(left_);
    inside_.renew();
    inside_.set(pivot);
    const std::span<const Index> own = graph_.list(pivot);
    const auto split = to_size(graph_.adjacent(pivot));
    Index count = gather(own.first(split), into, 0);
    for (const Index element : own.subspan(split))
    {
        if (graph_.state(element) == State::Element)
        {
            count = gather(graph_.list(element), into, count);
            graph_.mark(element, State::Absorbed);
        }
    }
    graph_.mark(pivot, State::Element);
    graph_.close(pivot, count);
    weight_[to_size(pivot)] = weight_of(graph_.list(pivot));
}

Index Elimination::gather(std::span<const Index> nodes, std::span<Index> into, Index count)
{
    for (const Index node : nodes)
    {
        if (graph_.state(node) == State::Variable && !inside_.has(node))
        {
            if (to_size(count) == into.size())
            {
                throw Error(ErrorKind::Internal, "quotient graph", "element past its room");
            }
            inside_.set(node);
            into[to_size(count)] = node;
            ++count;
        }
    }
    return count;
}

Index Elimination::weight_of(std::span<const Index> nodes) const
{
    Index total = 0;
    for (const Index node : nodes)
    {
        total += weight_[to_size(node)];
    }
    return total;
}

void Elimination::measure(Index pivot)
{
    scanned_.renew();
    for (const Index node : graph_.list(pivot))
    {
        subtract(node);
    }
}

void Elimination::subtract(Index node)
{
    const std::span<const Index> cells = graph_.list(node);
    for (const Index element : cells.subspan(to_size(graph_.adjacent(node))))
    {
        if (graph_.state(element) != State::Element)
        {
            continue;
        }
        if (!scanned_.has(element))
        {
            scanned_.set(element);
            external_[to_size(element)] = weight_[to_size(element)];
        }
        external_[to_size(element)] -= weight_[to_size(node)];
    }
}

void Elimination::refresh(Index pivot, Index node)
{
    queue_.remove(node);
    const std::span<Index> cells = graph_.list(node);
    const auto split = to_size(graph_.adjacent(node));
    Tally tally;
    for (std::size_t k = 0; k < split; ++k)
    {
        keep_variable(cells, cells[k], tally);
    }
    const Index adjacent = tally.kept;
    for (std::size_t k = split; k < cells.size(); ++k)
    {
        keep_element(cells, cells[k], tally);
    }
    cells[to_size(tally.kept)] = pivot;
    graph_.resize(node, adjacent, tally.kept + 1);
    degree_[to_size(node)] = degree_of(pivot, node, tally);
    twins_.add(node, tally.hash);
}

void Elimination::keep_variable(std::span<Index> cells, Index node, Tally &tally) const
{
    if (graph_.state(node) != State::Variable || inside_.has(node))
    {
        return;
    }
    cells[to_size(tally.kept)] = node;
    ++tally.kept;
    tally.adjacent += weight_[to_size(node)];
    tally.hash += node;
}

void Elimination::keep_element(std::span<Index> cells, Index element, Tally &tally)
{
    if (graph_.state(element) != State::Element)
    {
        return;
    }
    const Offset external = external_[to_size(element)];
    if (external == 0)
    {
        graph_.mark(element, State::Absorbed);
        return;
    }
    cells[to_size(tally.kept)] = element;
    ++tally.kept;
    tally.external += external;
    tally.hash += element;
}

Index Elimination::degree_of(Index pivot, Index node, const Tally &tally) const
{
    const Offset weight = weight_[to_size(node)];
    const Offset own = weight_[to_size(pivot)] - weight;
    const Offset most = left_ - weight;
    const Offset grown = degree_[to_size(node)] + own;
    const Offset bound = tally.adjacent + own + tally.external;
    return static_cast<Index>((std::min)({most, grown, bound}));
}

void Elimination::merge(Merge merge)
{
    const auto into = to_size(merge.into);
    const auto from = to_size(merge.from);
    weight_[into] += weight_[from];
    degree_[into] -= weight_[from];
    next_[to_size(last_[into])] = merge.from;
    last_[into] = last_[from];
    graph_.mark(merge.from, State::Merged);
}

void Elimination::prune(Index pivot)
{
    const std::span<Index> cells = graph_.list(pivot);
    Index kept = 0;
    for (const Index node : cells)
    {
        if (graph_.state(node) == State::Variable)
        {
            cells[to_size(kept)] = node;
            ++kept;
            queue_.push(node, degree_[to_size(node)]);
        }
    }
    graph_.resize(pivot, kept, kept);
}

void Elimination::finish()
{
    for (Index i = 0; i < size_; ++i)
    {
        if (graph_.state(i) == State::Dense)
        {
            order_[to_size(emitted_)] = i;
            ++emitted_;
        }
    }
}

}
