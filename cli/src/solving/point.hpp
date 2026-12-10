#pragma once

#include <biyos/biyos.h>

#include <string>

namespace biyos::cli
{

void write_point(const BIYOS_model *mdl, const BIYOS_result *res, const std::string &path);

}
