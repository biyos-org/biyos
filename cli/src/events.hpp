#pragma once

#include <biyos/biyos.h>

#include <string>

namespace biyos::cli
{

struct Printer
{
    decltype(&BIYOS_fmttext) format;
    std::string line;
    bool error_shown = false;
};

Printer printer_for(bool json);
void listen(BIYOS_env *env, Printer &printer, BIYOS_int level);

}
