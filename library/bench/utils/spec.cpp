#include "utils/spec.hpp"

#include "core/env/error.hpp"
#include "core/numbers.hpp"
#include "utils/integer.hpp"

#include <array>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

namespace biyos::bench
{

namespace
{

constexpr std::array kShapes{
    std::pair{std::string_view("grid"), Shape::Grid},
    std::pair{std::string_view("cube"), Shape::Cube},
    std::pair{std::string_view("front"), Shape::Front},
};

std::optional<Shape> shape_named(std::string_view name)
{
    for (const auto &[known, shape] : kShapes)
    {
        if (known == name)
        {
            return shape;
        }
    }
    return std::nullopt;
}

std::optional<Index> count_of(std::string_view field)
{
    const std::optional<Index> value = integer_of<Index>(field);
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
    const std::optional<Shape> shape = shape_named(text.substr(0, first));
    if (first == std::string_view::npos || !shape)
    {
        return std::nullopt;
    }
    const std::size_t second = text.find(':', first + 1);
    const std::optional<Index> size = count_of(text.substr(first + 1, second - first - 1));
    const std::optional<Index> other =
        second == std::string_view::npos ? std::nullopt : count_of(text.substr(second + 1));
    if (!size || !other || *size == 0)
    {
        throw Error(ErrorKind::InvalidArgument,
                    "spec '" + std::string(text) + "'",
                    "needs a positive size and a count, as grid:30:100");
    }
    return Spec{.shape = *shape, .first = *size, .second = *other};
}

}
