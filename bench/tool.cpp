#include "tool.hpp"

#include <array>
#include <cerrno>
#include <charconv>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <iostream>
#include <stdexcept>
#include <system_error>

namespace bench
{

namespace
{

constexpr std::string_view kOptimum = "--optimum";
constexpr unsigned kPrintable = 0x20;
constexpr std::size_t kEscape = sizeof "\\u0000";
constexpr std::size_t kDigits = 32;

std::string escaped(char c)
{
    const auto code = static_cast<unsigned char>(c);
    if (c == '"' || c == '\\')
    {
        return {'\\', c};
    }
    if (code >= kPrintable)
    {
        return {c};
    }
    std::array<char, kEscape> text{};
    std::snprintf(text.data(), text.size(), "\\u%04x", static_cast<unsigned>(code));
    return text.data();
}

std::optional<double> real_of(std::string_view text)
{
    constexpr std::string_view kStarts = "-.0123456789iInN";
    if (text.empty() || kStarts.find(text.front()) == std::string_view::npos ||
        text.find_first_of("xX") != std::string_view::npos)
    {
        return std::nullopt;
    }
    double value = 0;
#if defined(__cpp_lib_to_chars)
    const char *const end = text.data() + text.size();
    const std::from_chars_result read = std::from_chars(text.data(), end, value);
    const bool whole = read.ec == std::errc{} && read.ptr == end;
#else
    const std::string copy(text);
    char *end = nullptr;
    errno = 0;
    value = std::strtod(copy.c_str(), &end);
    const bool whole = end == copy.c_str() + copy.size() && errno != ERANGE;
#endif
    if (!whole)
    {
        return std::nullopt;
    }
    return value;
}

std::string json_string(std::string_view text)
{
    std::string line = "\"";
    for (const char c : text)
    {
        line += escaped(c);
    }
    return line + '"';
}

std::string json_number(double value)
{
    if (std::isnan(value))
    {
        return "NaN";
    }
    if (std::isinf(value))
    {
        return value > 0 ? "Infinity" : "-Infinity";
    }
    std::array<char, kDigits> text{};
    char *const end = text.data() + text.size();
    const std::to_chars_result written = std::to_chars(text.data(), end, value);
    return {text.data(), written.ptr};
}

std::string json_figure(const Figure &figure)
{
    if (const double *value = std::get_if<double>(&figure))
    {
        return json_number(*value);
    }
    return json_string(std::get<std::string>(figure));
}

}

void Stopwatch::lap(std::string_view phase)
{
    const std::chrono::duration<double> seconds = std::chrono::steady_clock::now() - start_;
    std::cout << phase << ' ' << seconds.count() << '\n';
    times_.emplace_back(phase, seconds.count());
    start_ = std::chrono::steady_clock::now();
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

std::optional<double> number_of(std::string_view text)
{
    if (text.starts_with('+') && !text.starts_with("+-"))
    {
        text.remove_prefix(1);
    }
    const std::optional<double> value = real_of(text);
    if (!value || !std::isfinite(*value))
    {
        return std::nullopt;
    }
    return value;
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

std::optional<Arguments> arguments_of(std::span<char *const> given)
{
    Arguments arguments;
    if (given.size() >= 2 && given.front() == kScratch)
    {
        arguments.scratch = given[1];
        given = given.subspan(2);
    }
    if (given.size() >= 2 && given[given.size() - 2] == kOptimum)
    {
        arguments.optimum = number_of(given.back());
        if (!arguments.optimum)
        {
            return std::nullopt;
        }
        given = given.first(given.size() - 2);
    }
    if (given.empty() || given.size() > 2)
    {
        return std::nullopt;
    }
    const std::optional<BIYOS_int> format = format_named(given.size() == 2 ? given[1] : "");
    if (!format)
    {
        return std::nullopt;
    }
    arguments.source = given.front();
    arguments.format = *format;
    return arguments;
}

int finish(const Outcome &outcome,
           const Times &times,
           std::string_view detail,
           const Figures &figures)
{
    if (!detail.empty())
    {
        std::cout << detail << '\n';
    }
    std::cout << "{\"outcome\": " << json_string(outcome.name) << ", \"times\": {";
    std::string_view separator;
    for (const auto &[phase, seconds] : times)
    {
        std::cout << separator << json_string(phase) << ": " << seconds;
        separator = ", ";
    }
    std::cout << "}, \"figures\": {";
    separator = {};
    for (const auto &[name, figure] : figures)
    {
        std::cout << separator << json_string(name) << ": " << json_figure(figure);
        separator = ", ";
    }
    std::cout << "}, \"detail\": " << json_string(detail) << "}\n";
    return outcome.code;
}

}
