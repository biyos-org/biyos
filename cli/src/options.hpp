#pragma once

#include <biyos/biyos.h>

#include <span>
#include <string>
#include <variant>
#include <vector>

namespace biyos::cli
{

using Value = std::variant<bool, BIYOS_int, BIYOS_real, std::string>;

struct Setting
{
    BIYOS_int option;
    BIYOS_int scope;
    Value value;
};

std::vector<Setting> settings_of(BIYOS_env *env, std::span<const std::string> words);
void set_options(BIYOS_env *env, std::span<const Setting> settings);
void set_options(BIYOS_model *mdl, std::span<const Setting> settings);

}
