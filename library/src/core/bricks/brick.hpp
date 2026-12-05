#pragma once

#include "core/options/options.hpp"

#include <concepts>
#include <string_view>

namespace biyos
{

class Brick
{
  public:
    Brick() = default;
    Brick(const Brick &) = delete;
    Brick &operator=(const Brick &) = delete;
    virtual ~Brick() = default;
};

template <typename R>
concept role = std::derived_from<R, Brick> && requires {
    { R::kRole } -> std::convertible_to<std::string_view>;
};

template <typename R>
concept selectable = role<R> && requires {
    { R::kOption } -> std::convertible_to<Option>;
};

}
