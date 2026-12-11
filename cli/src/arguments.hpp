#pragma once

#include <biyos/biyos.h>

#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace biyos::cli
{

constexpr std::string_view kAmpl = "-AMPL";

struct Arguments
{
    std::string command;
    std::vector<std::string> operands;
    std::string format;
    std::string output;
    bool json = false;
    BIYOS_int level = BIYOS_EVTLVL_INFO;
};

Arguments parse(std::span<char *const> words);

}
