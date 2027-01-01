#pragma once

#include "core/numbers.hpp"
#include "linalg/quotient/estimates.hpp"
#include "linalg/quotient/graph.hpp"
#include "linalg/quotient/marks.hpp"
#include "linalg/quotient/queue.hpp"
#include "linalg/quotient/twins.hpp"
#include "linalg/quotient/watches.hpp"
#include "linalg/sparse/pattern.hpp"

#include <span>
#include <vector>

namespace biyos::linalg::quotient
{

Index dense_of(Index size);

class Elimination
{
  public:
    void prepare(Index size, Offset entries);
    void run(const Pattern &pattern, std::span<Index> order);
    Offset reads() const noexcept;

  private:
    struct Tally
    {
        Index kept = 0;
        Offset adjacent = 0;
        Offset free = 0;
        Offset external = 0;
        Offset widest = 0;
        Offset hash = 0;
    };

    void check(const Pattern &pattern, std::span<Index> order) const;
    void start(const Pattern &pattern);
    void eliminate(Index pivot);
    void emit(Index pivot);
    void form(Index pivot);
    bool outside(Index node) const;
    Index gather(std::span<const Index> nodes, std::span<Index> into, Index count);
    Index weight_of(std::span<const Index> nodes) const;
    void absorb(Index pivot);
    void inspect(Index pivot, Index element);
    void touch(Index pivot, Index pivots);
    Offset beside(Index pivot, Index node) const;
    bool brief(Index pivot) const;
    void pair(Index pivot);
    void revisit(Index element);
    void settle(Index pivot);
    void measure(Index pivot);
    void subtract(Index node);
    void refresh(Index pivot, Index node);
    Tally prune(Index pivot, Index node);
    void rate(Index pivot, Index node, const Tally &tally);
    void keep_variable(std::span<Index> cells, Index node, Tally &tally) const;
    void keep_element(std::span<Index> cells, Index element, Tally &tally) const;
    void unite(Index pivot);
    void merge(Merge merge);
    void release(Index pivot);
    void requeue(Index pivot);
    void finish();

    Graph graph_;
    Queue queue_;
    Twins twins_;
    Watches watches_;
    Estimates estimates_;
    Marks inside_;
    Marks scanned_;
    std::vector<Index> weight_;
    std::vector<Offset> external_;
    std::vector<Index> next_;
    std::vector<Index> last_;
    std::span<Index> order_;
    Index size_ = 0;
    Offset entries_ = 0;
    Index emitted_ = 0;
    Index left_ = 0;
    Offset reads_ = 0;
};

}
