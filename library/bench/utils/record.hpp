#pragma once

#include "core/numbers.hpp"

#include <ostream>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

namespace biyos::bench
{

struct Outcome
{
    std::string_view name;
    int code;
};

constexpr Outcome kSolved{.name = "solved", .code = 0};
constexpr Outcome kInaccurate{.name = "inaccurate", .code = 1};
constexpr Outcome kError{.name = "error", .code = 2};
constexpr Outcome kMismatch{.name = "mismatch", .code = 3};
constexpr Outcome kSingular{.name = "singular", .code = 4};

using Figure = std::variant<Offset, Real, std::string_view>;
using Figures = std::vector<std::pair<std::string_view, Figure>>;

struct Record
{
    Outcome outcome;
    Figures times;
    Figures figures;
    std::string detail;
};

void print(const Record &record, std::ostream &out);

}
