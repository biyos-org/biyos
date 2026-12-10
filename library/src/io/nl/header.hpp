#pragma once

#include "core/numbers.hpp"
#include "io/utils/lines.hpp"
#include "model/model.hpp"

#include <array>
#include <optional>
#include <vector>

namespace biyos::nl
{

inline constexpr std::array kOptions{1, 1, 0};

enum class Encoding
{
    Text,
    Little,
    Big,
};

struct Header
{
    Index variables;
    Index constraints;
    Index objectives;
    Index defined;
    Index complements;
    Index logical;
    std::vector<VariableKind> kinds;
    Encoding encoding;
    std::vector<Offset> options;
    std::optional<Real> vbtol;
};

Header read_header(Lines &lines, Offset bytes);

}
