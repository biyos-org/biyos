#include "linalg/quotient/twins.hpp"

#include "core/numbers.hpp"
#include "linalg/quotient/graph.hpp"

#include <algorithm>
#include <span>

namespace biyos::linalg::quotient
{

namespace
{

constexpr Index kNone = -1;

}

void Twins::prepare(Index size)
{
    same_.prepare(size);
    heads_.assign(to_size(size), kNone);
    next_.assign(to_size(size), kNone);
    bucket_.assign(to_size(size), 0);
    merges_.assign(to_size(size), {});
    found_ = 0;
}

void Twins::add(Index node, Offset hash) noexcept
{
    const auto bucket = static_cast<Index>(hash % to_offset(heads_.size()));
    bucket_[to_size(node)] = bucket;
    next_[to_size(node)] = heads_[to_size(bucket)];
    heads_[to_size(bucket)] = node;
}

std::span<const Merge> Twins::find(const Graph &graph, std::span<const Index> nodes)
{
    found_ = 0;
    for (const Index node : nodes)
    {
        Index &head = heads_[to_size(bucket_[to_size(node)])];
        if (head != kNone)
        {
            const Index first = head;
            head = kNone;
            claim(graph, first);
        }
    }
    return std::span(merges_).first(found_);
}

void Twins::claim(const Graph &graph, Index head)
{
    for (Index a = head; a != kNone; a = next_[to_size(a)])
    {
        scan(graph, a);
        Index before = a;
        for (Index b = next_[to_size(a)]; b != kNone; b = next_[to_size(b)])
        {
            if (alike(graph, a, b))
            {
                merges_[found_] = {.into = a, .from = b};
                ++found_;
                next_[to_size(before)] = next_[to_size(b)];
            }
            else
            {
                before = b;
            }
        }
    }
}

void Twins::scan(const Graph &graph, Index node)
{
    same_.renew();
    for (const Index neighbour : graph.list(node))
    {
        same_.set(neighbour);
    }
}

bool Twins::alike(const Graph &graph, Index a, Index b) const
{
    const auto marked = [this](Index node) { return same_.has(node); };
    return graph.adjacent(a) == graph.adjacent(b) && graph.list(a).size() == graph.list(b).size() &&
           std::ranges::all_of(graph.list(b), marked);
}

}
