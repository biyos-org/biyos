#pragma once

#include "core/env/fault.hpp"
#include "core/env/pool.hpp"
#include "core/numbers.hpp"
#include "core/numeric/limits.hpp"
#include "core/timing/deadline.hpp"
#include "core/timing/timer.hpp"
#include "linalg/kernel/kernel.hpp"
#include "linalg/numeric/budget.hpp"
#include "linalg/numeric/entries.hpp"
#include "linalg/numeric/pass.hpp"
#include "linalg/numeric/split.hpp"
#include "linalg/numeric/stack.hpp"
#include "linalg/numeric/store.hpp"
#include "linalg/numeric/tally.hpp"
#include "linalg/pivot/pivot.hpp"
#include "linalg/shelves/layout.hpp"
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
    const Deadline *deadline;
    numeric::Quota quota{};
};

struct Threads
{
    Pool &pool;
    std::size_t count;
    Offset grain;
};

class Shelves
{
  public:
    explicit Shelves(const Threads &threads);

    void analyse(const symbolic::Tree &tree, const Pivoting &pivoting);

    bool run(const Job &job);
    void eliminate(const Job &job, Timing timing);
    numeric::Room grow();
    numeric::Room reserved() const noexcept;
    numeric::Tally tally() const noexcept;

    const numeric::Store &store() const noexcept;
    Offset peak() const noexcept;
    symbolic::Load growth() const noexcept;
    bool spent() const noexcept;
    bool interrupted() const noexcept;
    Index front() const noexcept;

  private:
    struct Lane
    {
        std::unique_ptr<Pivoting> pivoting;
        numeric::Scratch scratch;
        numeric::Stack stack;
    };

    struct Runner
    {
        Shelves &shelves;
        const Job &job;
        Fault &fault;

        void operator()(std::size_t task, std::size_t worker) const noexcept;
    };

    numeric::Outcome pass(const Job &job,
                          Index shelf,
                          Lane &lane,
                          Kernel &kernel,
                          numeric::Quota quota);
    numeric::Quota left_of(const numeric::Quota &quota) const noexcept;
    Lane &lane_of(std::size_t task, std::size_t worker) noexcept;
    bool unfinished() const noexcept;
    bool task(Index shelf) const noexcept;
    bool in_place(Index shelf) const noexcept;
    void reserve();

    Threads threads_;
    numeric::Split split_;
    std::vector<numeric::Budget> budgets_;
    Layout layout_{};
    std::vector<Index> bases_;
    numeric::Store store_;
    std::vector<numeric::Stack> held_;
    std::vector<Lane> lanes_;
    std::size_t top_lanes_ = 1;
    std::vector<numeric::Outcome> outcomes_;
    Index size_ = 0;
    Index nodes_ = 0;
    bool dedicated_ = false;
    bool ready_ = false;
};

}
