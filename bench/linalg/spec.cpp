#include "linalg/spec.hpp"

#include "tool.hpp"

#include <biyos/biyos.h>

#include <array>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>

namespace bench
{

namespace
{

constexpr std::array kShapes{
    std::pair{std::string_view("grid"), BIYOS_index{2}},
    std::pair{std::string_view("cube"), BIYOS_index{3}},
};

std::optional<BIYOS_index> dimensions_of(std::string_view name)
{
    for (const auto &[known, dimensions] : kShapes)
    {
        if (known == name)
        {
            return dimensions;
        }
    }
    return std::nullopt;
}

std::optional<BIYOS_index> count_of(std::string_view field)
{
    const std::optional<BIYOS_index> value = integer_of<BIYOS_index>(field);
    if (!value || *value < 0)
    {
        return std::nullopt;
    }
    return value;
}

}

std::optional<Spec> spec_of(std::string_view text)
{
    const std::size_t first = text.find(':');
    const std::optional<BIYOS_index> dimensions = dimensions_of(text.substr(0, first));
    if (first == std::string_view::npos || !dimensions)
    {
        return std::nullopt;
    }
    const std::size_t second = text.find(':', first + 1);
    const std::optional<BIYOS_index> side = count_of(text.substr(first + 1, second - first - 1));
    const std::optional<BIYOS_index> rows =
        second == std::string_view::npos ? std::nullopt : count_of(text.substr(second + 1));
    if (!side || !rows || *side == 0)
    {
        throw std::runtime_error("spec '" + std::string(text) +
                                 "': needs a positive size and a count, as grid:30:100");
    }
    return Spec{.dimensions = *dimensions, .side = *side, .rows = *rows};
}

}
