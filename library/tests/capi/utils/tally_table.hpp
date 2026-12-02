#pragma once

#include "tally.hpp"

#include "capi/bricks/bound.hpp"
#include "core/env/env.hpp"

#include <cstddef>
#include <memory>
#include <span>
#include <string>

namespace biyos::test
{

struct TallyTable
{
    std::size_t size;
    int (*count)(void *data, const int *values, std::size_t size, std::size_t *found);
    int (*prepare)(void *data, std::size_t most);
};

class UserTally final : public Tally
{
  public:
    using Role = Tally;
    using Table = TallyTable;

    static constexpr std::size_t kFirst = offsetof(TallyTable, prepare);

    explicit UserTally(const capi::Bound<TallyTable> &bound);

    static void check(const TallyTable &table);

    void prepare(std::size_t most) override;
    std::size_t count(std::span<const int> values) override;

  private:
    TallyTable table_;
    void *data_;
    std::string label_;
};

int count_positive(void *data, const int *values, std::size_t size, std::size_t *found);
int prepare_nothing(void *data, std::size_t most);

std::unique_ptr<Env> user_env();

}
