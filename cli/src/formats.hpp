#pragma once

#include <biyos/biyos.h>

#include <string_view>

namespace biyos::cli
{

BIYOS_int format_named(std::string_view name);
BIYOS_int format_of(std::string_view path);
BIYOS_int read_format(std::string_view path, std::string_view name);

}
