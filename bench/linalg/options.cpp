#include "linalg/options.hpp"

#include "tool.hpp"

#include <biyos/biyos.h>

#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>

namespace bench
{

namespace
{

[[noreturn]] void refuse(const std::string &name, std::string_view text)
{
    throw std::runtime_error("option '" + name + "': cannot take '" + std::string(text) + "'");
}

BIYOS_int int_of(const std::string &name, std::string_view text)
{
    const std::optional<BIYOS_int> value = integer_of<BIYOS_int>(text);
    if (!value)
    {
        refuse(name, text);
    }
    return *value;
}

double real_of(const std::string &name, std::string_view text)
{
    const std::optional<double> value = number_of(text);
    if (!value)
    {
        refuse(name, text);
    }
    return *value;
}

}

void set_option(BIYOS_env *env, std::string_view argument)
{
    const std::size_t equals = argument.find('=');
    if (equals == std::string_view::npos)
    {
        throw std::runtime_error(std::string(argument) + ": is not name=value");
    }
    const std::string name(argument.substr(0, equals));
    const std::string text(argument.substr(equals + 1));
    BIYOS_int option = 0;
    check(env, BIYOS_getoptid(env, name.c_str(), &option));
    BIYOS_int kind = 0;
    check(env, BIYOS_getoptknd(env, option, &kind));
    if (kind == BIYOS_OPTKND_BOOL)
    {
        check(env, BIYOS_setenvboolopt(env, option, int_of(name, text) != 0 ? 1 : 0));
    }
    else if (kind == BIYOS_OPTKND_INT)
    {
        check(env, BIYOS_setenvintopt(env, option, int_of(name, text)));
    }
    else if (kind == BIYOS_OPTKND_DBL)
    {
        check(env, BIYOS_setenvdblopt(env, option, real_of(name, text)));
    }
    else if (kind == BIYOS_OPTKND_STR)
    {
        check(env, BIYOS_setenvstropt(env, option, text.c_str()));
    }
    else
    {
        throw std::runtime_error("option '" + name + "': has no text form here");
    }
}

}
