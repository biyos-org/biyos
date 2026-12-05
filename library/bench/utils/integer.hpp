#pragma once

#include <charconv>
#include <optional>
#include <string_view>
#include <system_error>

namespace biyos::bench
{

template <typename T> std::optional<T> integer_of(std::string_view text)
{
    T value = 0;
    const char *last = text.data() + text.size();
    const std::from_chars_result result = std::from_chars(text.data(), last, value);
    if (result.ec != std::errc() || result.ptr != last)
    {
        return std::nullopt;
    }
    return value;
}

}
