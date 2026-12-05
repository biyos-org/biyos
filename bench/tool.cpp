#include "tool.hpp"

#include <iostream>
#include <stdexcept>

namespace bench
{

void Stopwatch::lap(const char *phase)
{
    const std::chrono::steady_clock::time_point now = std::chrono::steady_clock::now();
    const std::chrono::duration<double> seconds = now - start_;
    std::cout << phase << ' ' << seconds.count() << '\n';
    start_ = now;
}

std::string message_of(BIYOS_env *env, BIYOS_status status)
{
    BIYOS_error error{};
    error.size = sizeof error;
    if (BIYOS_lasterror(env, &error) != BIYOS_OK || error.msg == nullptr || *error.msg == '\0')
    {
        return "status " + std::to_string(status);
    }
    return error.msg;
}

void check(BIYOS_env *env, BIYOS_status status)
{
    if (status != BIYOS_OK)
    {
        throw std::runtime_error(message_of(env, status));
    }
}

EnvPtr new_env()
{
    BIYOS_env *env = nullptr;
    if (BIYOS_newenv(&env) != BIYOS_OK)
    {
        throw std::runtime_error("no environment");
    }
    return EnvPtr(env);
}

ModelPtr read_model(BIYOS_env *env, const char *path, BIYOS_int format)
{
    BIYOS_model *model = nullptr;
    check(env, BIYOS_readmdl(env, path, format, &model));
    return ModelPtr(model);
}

std::optional<BIYOS_int> format_named(std::string_view name)
{
    if (name.empty())
    {
        return BIYOS_FILEFMT_MPS;
    }
    if (name == "fixed")
    {
        return BIYOS_FILEFMT_FIXMPS;
    }
    if (name == "nl")
    {
        return BIYOS_FILEFMT_NL;
    }
    if (name == "cbf")
    {
        return BIYOS_FILEFMT_CBF;
    }
    return std::nullopt;
}

}
