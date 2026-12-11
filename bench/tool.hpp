#pragma once

#include <biyos/biyos.h>

#include <charconv>
#include <chrono>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <variant>
#include <vector>

namespace bench
{

struct Outcome
{
    std::string_view name;
    int code;
};

constexpr Outcome kError{.name = "error", .code = 2};
constexpr std::string_view kScratch = "--scratch";

using Times = std::vector<std::pair<std::string_view, double>>;
using Figure = std::variant<double, std::string>;
using Figures = std::vector<std::pair<std::string, Figure>>;

struct EnvFree
{
    void operator()(BIYOS_env *env) const { BIYOS_freeenv(env); }
};

struct ModelFree
{
    void operator()(BIYOS_model *model) const { BIYOS_freemdl(model); }
};

using EnvPtr = std::unique_ptr<BIYOS_env, EnvFree>;
using ModelPtr = std::unique_ptr<BIYOS_model, ModelFree>;

class Stopwatch
{
  public:
    void lap(std::string_view phase);
    const Times &times() const { return times_; }

  private:
    std::chrono::steady_clock::time_point start_ = std::chrono::steady_clock::now();
    Times times_;
};

struct Arguments
{
    std::string scratch;
    std::string source;
    BIYOS_int format = BIYOS_FILEFMT_MPS;
    std::optional<double> optimum;
};

std::string message_of(BIYOS_env *env, BIYOS_status status);
void check(BIYOS_env *env, BIYOS_status status);
EnvPtr new_env();
ModelPtr read_model(BIYOS_env *env, const char *path, BIYOS_int format);
std::optional<double> number_of(std::string_view text);
std::optional<BIYOS_int> format_named(std::string_view name);
std::optional<Arguments> arguments_of(std::span<char *const> given);
int finish(const Outcome &outcome,
           const Times &times,
           std::string_view detail = {},
           const Figures &figures = {});

template <typename T> std::optional<T> integer_of(std::string_view text)
{
    T value = 0;
    const char *const end = text.data() + text.size();
    const std::from_chars_result read = std::from_chars(text.data(), end, value);
    if (read.ec != std::errc{} || read.ptr != end)
    {
        return std::nullopt;
    }
    return value;
}

}
