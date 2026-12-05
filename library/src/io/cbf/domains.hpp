#pragma once

#include "core/numbers.hpp"
#include "model/model.hpp"

#include <optional>
#include <string>
#include <string_view>
#include <variant>

namespace biyos::cbf
{

enum class Linear
{
    Free,
    Nonnegative,
    Nonpositive,
    Zero,
};

inline constexpr Index kNoTable = -1;

struct Conic
{
    ConeKind kind;
    Index table;
};

using Domain = std::variant<Linear, Conic>;

std::optional<Domain> domain_of(std::string_view word);
std::string word_of(const Domain &domain);
Real lower_of(Linear linear) noexcept;
Real upper_of(Linear linear) noexcept;

}
