#pragma once

#include <biyos/biyos.h>

#include <chrono>
#include <memory>
#include <optional>
#include <string>
#include <string_view>

namespace bench
{

constexpr int kError = 2;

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
    void lap(const char *phase);

  private:
    std::chrono::steady_clock::time_point start_ = std::chrono::steady_clock::now();
};

std::string message_of(BIYOS_env *env, BIYOS_status status);
void check(BIYOS_env *env, BIYOS_status status);
EnvPtr new_env();
ModelPtr read_model(BIYOS_env *env, const char *path, BIYOS_int format);
std::optional<BIYOS_int> format_named(std::string_view name);

}
