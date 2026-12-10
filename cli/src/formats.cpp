#include "formats.hpp"

#include "errors.hpp"

#include <algorithm>
#include <array>
#include <string>

namespace biyos::cli
{

namespace
{

struct Format
{
    std::string_view name;
    std::string_view extension;
    BIYOS_int code;
};

constexpr std::array kFormats = {
    Format{.name = "mps", .extension = ".mps", .code = BIYOS_FILEFMT_MPS},
    Format{.name = "fixmps", .extension = "", .code = BIYOS_FILEFMT_FIXMPS},
    Format{.name = "nl", .extension = ".nl", .code = BIYOS_FILEFMT_NL},
    Format{.name = "bys", .extension = ".bys", .code = BIYOS_FILEFMT_BYS},
    Format{.name = "cbf", .extension = ".cbf", .code = BIYOS_FILEFMT_CBF},
};

std::string_view extension_of(std::string_view path)
{
    const std::size_t dot = path.rfind('.');
    if (dot == std::string_view::npos || path.find_first_of("/\\", dot) != std::string_view::npos)
    {
        return {};
    }
    return path.substr(dot);
}

char lower(char c)
{
    return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c;
}

bool same_letters(std::string_view one, std::string_view two)
{
    return std::ranges::equal(one, two, {}, lower, lower);
}

}

BIYOS_int format_named(std::string_view name)
{
    for (const Format &format : kFormats)
    {
        if (format.name == name)
        {
            return format.code;
        }
    }
    throw Usage{.problem = "unknown format '" + std::string(name) + "'"};
}

BIYOS_int format_of(std::string_view path)
{
    const std::string_view extension = extension_of(path);
    for (const Format &format : kFormats)
    {
        if (!extension.empty() && same_letters(format.extension, extension))
        {
            return format.code;
        }
    }
    throw Usage{.problem = "no format for '" + std::string(path) + "', give --format"};
}

BIYOS_int read_format(std::string_view path, std::string_view name)
{
    return name.empty() ? format_of(path) : format_named(name);
}

}
