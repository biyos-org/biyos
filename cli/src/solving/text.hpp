#pragma once

#include <biyos/biyos.h>

#include <string>

namespace biyos::cli
{

std::string termination_name(BIYOS_int code);
std::string status_name(BIYOS_int code);
std::string claim_name(BIYOS_int code);
std::string fit_name(BIYOS_int code);
std::string verdict_name(BIYOS_int code);
std::string number_text(BIYOS_real value);

}
