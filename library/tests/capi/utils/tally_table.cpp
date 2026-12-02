#include "tally_table.hpp"

#include "entered.hpp"

#include "capi/bricks/bound.hpp"
#include "capi/bricks/bricks.hpp"
#include "capi/utils/entry.hpp"
#include "capi/utils/returns.hpp"
#include "core/env/env.hpp"

#include <algorithm>
#include <cstddef>
#include <memory>
#include <span>
#include <string>

namespace biyos::test
{

UserTally::UserTally(const capi::Bound<TallyTable> &bound)
    : table_(bound.table), data_(bound.data), label_(bound.label)
{
}

void UserTally::check(const TallyTable &table)
{
    capi::require(table.count, "count");
}

void UserTally::prepare(std::size_t most)
{
    if (table_.prepare != nullptr)
    {
        capi::check_return(table_.prepare(data_, most), label_, "prepare");
    }
}

std::size_t UserTally::count(std::span<const int> values)
{
    std::size_t found = 0;
    capi::check_return(table_.count(data_, values.data(), values.size(), &found), label_, "count");
    return found;
}

int count_positive(void *, const int *values, std::size_t size, std::size_t *found)
{
    const auto positive = [](int value) { return value > 0; };
    *found = static_cast<std::size_t>(std::count_if(values, values + size, positive));
    return 0;
}

int prepare_nothing(void *, std::size_t)
{
    return 0;
}

std::unique_ptr<Env> user_env()
{
    static constexpr TallyTable kTable{
        .size = sizeof(TallyTable),
        .count = count_positive,
        .prepare = prepare_nothing,
    };
    auto env = tally_env();
    entered<capi::add_brick<UserTally>>(*env, "user", &kTable, static_cast<void *>(nullptr));
    return env;
}

}
