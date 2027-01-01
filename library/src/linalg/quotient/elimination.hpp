#pragma once

#include "core/numbers.hpp"
#include "linalg/quotient/graph.hpp"
#include "linalg/quotient/marks.hpp"
#include "linalg/quotient/queue.hpp"
#include "linalg/quotient/twins.hpp"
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

  private:
    struct Tally
    {
        Index kept = 0;
        Offset adjacent = 0;
        Offset external = 0;
        Offset hash = 0;
    };

    void check(const Pattern &pattern, std::span<Index> order) const;
    void start(const Pattern &pattern);
    void eliminate(Index pivot);
    void emit(Index pivot);
    void form(Index pivot);
    Index gather(std::span<const Index> nodes, std::span<Index> into, Index count);
    Index weight_of(std::span<const Index> nodes) const;
    void measure(Index pivot);
    void subtract(Index node);
    void refresh(Index pivot, Index node);
    void keep_variable(std::span<Index> cells, Index node, Tally &tally) const;
    void keep_element(Index pivot, std::span<Index> cells, Index element, Tally &tally);
    Index degree_of(Index pivot, Index node, const Tally &tally) const;
    void merge(Merge merge);
    void prune(Index pivot);
    void finish();

    Graph graph_;
    Queue queue_;
    Twins twins_;
    Marks inside_;
    Marks scanned_;
    std::vector<Index> weight_;
    std::vector<Index> degree_;
    std::vector<Offset> external_;
    std::vector<Index> next_;
    std::vector<Index> last_;
    std::span<Index> order_;
    Index size_ = 0;
    Offset entries_ = 0;
    Index emitted_ = 0;
    Index left_ = 0;
};

}
