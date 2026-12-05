#pragma once

#include "core/numbers.hpp"

#include <optional>
#include <string_view>

namespace biyos::bench
{

enum class Shape
{
    Grid,
    Cube,
    Front,
};

struct Spec
{
    Shape shape;
    Index first;
    Index second;
};

std::optional<Spec> spec_of(std::string_view text);

}
