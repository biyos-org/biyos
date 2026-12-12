#pragma once

#include "core/numbers.hpp"
#include "core/text/text.hpp"

#include <cstdint>
#include <span>
#include <string>
#include <string_view>

namespace biyos::linalg
{

constexpr Index kAlone = -1;

[[noreturn]] void refuse(const std::string &object, const std::string &reason);
void check_pairs(Index size, std::span<const Index> pairs);
void check_signs(Index n, std::span<const std::int8_t> signs);

template <typename T> void check_length(std::string_view what, std::span<const T> items, Index n)
{
    if (!items.empty() && items.size() != to_size(n))
    {
        refuse(std::string(what), text_of(items.size()) + " for size " + text_of(n));
    }
}

}
