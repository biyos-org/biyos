#pragma once

#include <biyos/biyos.h>

#include <optional>
#include <string_view>

namespace bench
{

struct Spec
{
    BIYOS_index dimensions;
    BIYOS_index side;
    BIYOS_index rows;
};

std::optional<Spec> spec_of(std::string_view text);

}
