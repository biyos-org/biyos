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

constexpr double kDenseScale = 100.0;
constexpr Offset kDelayCost = 50;

}

Index dense_of(Index size)
{
    return static_cast<Index>(std::sqrt(kDenseScale * size));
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
    watches_.prepare(size);
    estimates_.prepare(size);
    inside_.prepare(size);
    scanned_.prepare(size);
    weight_.assign(to_size(size), 0);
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
        const Index element = estimates_.pending(queue_.front());
        if (element == kNone)
        {
            eliminate(queue_.pop());
        }
        else
        {
            revisit(element);
        }
    }
    finish();
}

Offset Elimination::reads() const noexcept
{
    return reads_;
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
    watches_.clear();
    emitted_ = 0;
    left_ = 0;
    reads_ = 0;
    for (Index i = 0; i < size_; ++i)
    {
        weight_[to_size(i)] = 1;
        next_[to_size(i)] = kNone;
        last_[to_size(i)] = i;
        if (graph_.state(i) == State::Variable)
        {
            estimates_.start(i, graph_.adjacent(i));
            queue_.push(i, graph_.adjacent(i));
            ++left_;
        }
    }
}

void Elimination::eliminate(Index pivot)
{
    emit(pivot);
    const Index pivots = weight_[to_size(pivot)];
    left_ -= pivots;
    form(pivot);
    if (graph_.list(pivot).empty())
    {
        return;
    }
    absorb(pivot);
    touch(pivot, pivots);
    if (brief(pivot))
    {
        settle(pivot);
    }
    else
    {
        pair(pivot);
    }
    requeue(pivot);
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
            graph_.absorb(element, pivot);
        }
    }
    graph_.mark(pivot, State::Element);
    graph_.close(pivot, count);
    weight_[to_size(pivot)] = weight_of(graph_.list(pivot));
}

bool Elimination::outside(Index node) const
{
    return graph_.state(node) == State::Variable && !inside_.has(node);
}

Index Elimination::gather(std::span<const Index> nodes, std::span<Index> into, Index count)
{
    reads_ += to_offset(nodes.size());
    for (const Index node : nodes)
    {
        if (outside(node))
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

void Elimination::absorb(Index pivot)
{
    for (const Index node : graph_.list(pivot))
    {
        Index element = watches_.take(node);
        while (element != kNone)
        {
            const Index next = watches_.after(element);
            inspect(pivot, element);
            element = next;
        }
    }
    watches_.watch(pivot, graph_.list(pivot).front());
}

void Elimination::inspect(Index pivot, Index element)
{
    if (graph_.state(element) != State::Element)
    {
        return;
    }
    Index inner = 0;
    for (const Index node : graph_.list(element))
    {
        ++reads_;
        if (outside(node))
        {
            graph_.trim(element, inner);
            watches_.watch(element, node);
            return;
        }
        ++inner;
    }
    graph_.absorb(element, pivot);
}

void Elimination::touch(Index pivot, Index pivots)
{
    for (const Index node : graph_.list(pivot))
    {
        estimates_.touch(node,
                         {.element = pivot,
                          .pivots = pivots,
                          .beside = beside(pivot, node),
                          .most = Offset{left_} - weight_[to_size(node)]});
    }
}

Offset Elimination::beside(Index pivot, Index node) const
{
    return Offset{weight_[to_size(pivot)]} - weight_[to_size(node)];
}

bool Elimination::brief(Index pivot) const
{
    const std::span<const Index> nodes = graph_.list(pivot);
    Offset cells = 0;
    for (const Index node : nodes)
    {
        cells += to_offset(graph_.list(node).size());
    }
    return cells <= kDelayCost * to_offset(nodes.size());
}

void Elimination::pair(Index pivot)
{
    for (const Index node : graph_.list(pivot))
    {
        if (to_offset(graph_.list(node).size()) <= kDelayCost)
        {
            prune(pivot, node);
        }
    }
    unite(pivot);
}

void Elimination::revisit(Index element)
{
    graph_.tidy(element);
    inside_.renew();
    inside_.set(element);
    for (const Index node : graph_.list(element))
    {
        inside_.set(node);
    }
    settle(element);
    requeue(element);
}

void Elimination::settle(Index pivot)
{
    measure(pivot);
    for (const Index node : graph_.list(pivot))
    {
        refresh(pivot, node);
    }
    unite(pivot);
    release(pivot);
}

void Elimination::measure(Index pivot)
{
    scanned_.renew();
    for (const Index node : graph_.list(pivot))
    {
        if (estimates_.ragged(node))
        {
            reads_ += to_offset(graph_.list(node).size());
            graph_.tidy(node);
        }
        subtract(node);
    }
}

void Elimination::subtract(Index node)
{
    const std::span<const Index> cells = graph_.list(node);
    const std::span<const Index> elements = cells.subspan(to_size(graph_.adjacent(node)));
    reads_ += to_offset(elements.size());
    for (const Index element : elements)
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
    if (estimates_.pending(node) == pivot)
    {
        rate(pivot, node, prune(pivot, node));
    }
    else if (estimates_.ragged(node))
    {
        prune(pivot, node);
    }
}

Elimination::Tally Elimination::prune(Index pivot, Index node)
{
    const std::span<Index> cells = graph_.list(node);
    const auto split = to_size(graph_.adjacent(node));
    reads_ += to_offset(cells.size());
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
    estimates_.read(node);
    twins_.add(node, tally.hash);
    return tally;
}

void Elimination::rate(Index pivot, Index node, const Tally &tally)
{
    const Offset farther = (std::max)(tally.adjacent, tally.free + tally.widest);
    const Offset least = beside(pivot, node) + farther;
    const Offset most = beside(pivot, node) + tally.adjacent + tally.external;
    estimates_.narrow(node, least, most);
}

void Elimination::keep_variable(std::span<Index> cells, Index node, Tally &tally) const
{
    if (!outside(node))
    {
        return;
    }
    cells[to_size(tally.kept)] = node;
    ++tally.kept;
    tally.adjacent += weight_[to_size(node)];
    tally.free += estimates_.covered(node) ? 0 : weight_[to_size(node)];
    tally.hash += node;
}

void Elimination::keep_element(std::span<Index> cells, Index element, Tally &tally) const
{
    if (graph_.state(element) != State::Element || inside_.has(element))
    {
        return;
    }
    const Offset external = external_[to_size(element)];
    cells[to_size(tally.kept)] = element;
    ++tally.kept;
    tally.external += external;
    tally.widest = (std::max)(tally.widest, external);
    tally.hash += element;
}

void Elimination::unite(Index pivot)
{
    const std::span<const Merge> merges = twins_.find(graph_, graph_.list(pivot));
    for (const Merge merged : merges)
    {
        merge(merged);
    }
    if (!merges.empty())
    {
        graph_.tidy(pivot);
    }
}

void Elimination::merge(Merge merge)
{
    const auto into = to_size(merge.into);
    const auto from = to_size(merge.from);
    weight_[into] += weight_[from];
    estimates_.lower(merge.into, weight_[from]);
    next_[to_size(last_[into])] = merge.from;
    last_[into] = last_[from];
    watches_.move(merge.from, merge.into);
    queue_.remove(merge.from);
    graph_.mark(merge.from, State::Merged);
}

void Elimination::release(Index pivot)
{
    for (const Index node : graph_.list(pivot))
    {
        if (estimates_.pending(node) == pivot)
        {
            estimates_.release(node);
        }
    }
}

void Elimination::requeue(Index pivot)
{
    for (const Index node : graph_.list(pivot))
    {
        queue_.move(node, estimates_.key(node));
    }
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
