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

template <sized_table Table> std::size_t known_size(const Table &table, std::size_t first)
{
    static_assert(offsetof(Table, size) == 0);
    if (table.size < first)
    {
        refuse_size(table.size, "below " + text_of(first));
    }
    const std::size_t known = (std::min)(table.size, sizeof(Table));
    if (known % kWord != 0)
    {
        refuse_size(table.size, "ending inside a member");
    }
    return known;
}

template <sized_table Table> Table read_table(const Table *table, std::size_t first)
{
    const std::size_t known = known_size(*require(table, "table"), first);
    Table read{};
    std::memcpy(&read, table, known);
    return read;
}

template <sized_table Table> void write_table(const Table &from, Table *table, std::size_t first)
{
    const std::size_t known = known_size(*require(table, "table"), first);
    Table written = from;
    written.size = table->size;
    std::memcpy(table, &written, known);
}

}
