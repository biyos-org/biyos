#pragma once

#include "capi/utils/entry.hpp"
#include "core/env/error.hpp"
#include "core/text/text.hpp"

#include <algorithm>
#include <concepts>
#include <cstddef>
#include <cstring>
#include <string>
#include <string_view>
#include <type_traits>

namespace biyos::capi
{

inline constexpr std::size_t kWord = sizeof(std::size_t);

static_assert(sizeof(void (*)()) == kWord);

template <typename Table>
concept sized_table =
    std::is_trivially_copyable_v<Table> && std::is_standard_layout_v<Table> &&
    std::same_as<decltype(Table::size), std::size_t> && sizeof(Table) % kWord == 0;

[[noreturn]] inline void refuse_size(std::size_t size, std::string_view reason)
{
    const std::string text = "has size " + text_of(size) + ", " + std::string(reason);
    throw Error(ErrorKind::InvalidArgument, "argument 'table'", text);
}

template <sized_table Table> Table read_table(const Table *table, std::size_t first)
{
    static_assert(offsetof(Table, size) == 0);
    const std::size_t size = require(table, "table")->size;
    if (size < first)
    {
        refuse_size(size, "below " + text_of(first));
    }
    const std::size_t known = (std::min)(size, sizeof(Table));
    if (known % kWord != 0)
    {
        refuse_size(size, "ending inside a member");
    }
    Table read{};
    std::memcpy(&read, table, known);
    return read;
}

}
