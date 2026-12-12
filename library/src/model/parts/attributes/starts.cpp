#include "model/parts/attributes/starts.hpp"

#include "core/env/error.hpp"
#include "core/numbers.hpp"
#include "model/utils/checks.hpp"
#include "model/utils/renumber.hpp"

#include <algorithm>
#include <cstddef>
#include <span>
#include <string>
#include <string_view>

namespace biyos
{

namespace
{

void check(std::string_view noun,
           std::string_view what,
           Index size,
           std::span<const Index> indices,
           std::span<const Real> values)
{
    if (!values.empty() && values.size() != indices.size())
    {
        throw Error(ErrorKind::Internal, "model", "indices and starts differ in number");
    }
    for (const Index index : indices)
    {
        check_index(noun, index, size);
    }
    for (std::size_t k = 0; k < values.size(); ++k)
    {
        const std::string_view fault = value_fault(values[k]);
        if (!fault.empty())
        {
            refuse(noun, indices[k], std::string(what) + " " + std::string(fault));
        }
    }
}

}

Real RecordStarts::at(Index index) const noexcept
{
    return to_size(index) < values_.size() ? values_[to_size(index)] : kNoStart;
}

void RecordStarts::set(std::string_view noun,
                       std::string_view what,
                       Index size,
                       std::span<const Index> indices,
                       std::span<const Real> values)
{
    check(noun, what, size, indices, values);
    if (values.empty())
    {
        return;
    }
    const auto needed = to_size((std::ranges::max)(indices)) + 1;
    values_.resize((std::max)(values_.size(), needed), kNoStart);
    for (std::size_t k = 0; k < indices.size(); ++k)
    {
        values_[to_size(indices[k])] = values[k];
    }
}

void RecordStarts::remove(std::string_view noun, Index size, std::span<const Index> indices)
{
    for (const Index index : indices)
    {
        check_index(noun, index, size);
    }
    for (const Index index : indices)
    {
        if (to_size(index) < values_.size())
        {
            values_[to_size(index)] = kNoStart;
        }
    }
}

void RecordStarts::renumber(std::span<const Index> map) noexcept
{
    std::size_t kept = 0;
    for (std::size_t k = 0; k < values_.size(); ++k)
    {
        if (map[k] != kDeleted)
        {
            values_[kept] = values_[k];
            ++kept;
        }
    }
    values_.resize(kept);
}

}
