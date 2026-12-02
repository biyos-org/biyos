#pragma once

#include "core/numbers.hpp"
#include "linalg/kernel/kernel.hpp"
#include "linalg/numeric/budget.hpp"
#include "linalg/numeric/entries.hpp"
#include "linalg/numeric/pass.hpp"
#include "linalg/numeric/split.hpp"
#include "linalg/numeric/stack.hpp"
#include "linalg/numeric/store.hpp"
#include "linalg/numeric/tally.hpp"
#include "linalg/pivot/pivot.hpp"
#include "linalg/symbolic/analyse.hpp"
#include "linalg/symbolic/forest.hpp"

#include <cstddef>
#include <memory>
#include <vector>

namespace biyos::linalg
{

struct Job
{
    const symbolic::Tree &tree;
    const symbolic::Children &children;
    const numeric::Entries &entries;
    numeric::Input input;
    Kernel &kernel;
};

class Shelves
{
  public:
    void analyse(const symbolic::Tree &tree,
                 Offset grain,
                 const Pivoting &pivoting,
                 std::size_t lanes);

    bool run(const Job &job);
    numeric::Room grow();
    numeric::Tally tally() const noexcept;

    const numeric::Store &store() const noexcept;
    Offset peak() const noexcept;
    Index front() const noexcept;

  private:
    struct Lane
    {
        std::unique_ptr<Pivoting> pivoting;
        numeric::Scratch scratch;
    };

    numeric::Outcome pass(const Job &job, Index shelf, Lane &lane);
    void reserve();

    numeric::Split split_;
    std::vector<numeric::Budget> budgets_;
    std::vector<Index> bases_;
    numeric::Store store_;
    std::vector<numeric::Stack> stacks_;
    std::vector<Lane> lanes_;
    std::vector<numeric::Outcome> outcomes_;
    Index size_ = 0;
    Index nodes_ = 0;
};

}
