#pragma once

#include <span>
#include <string>
#include <vector>

namespace biyos::cli
{

struct Arguments
{
    std::string command;
    std::vector<std::string> operands;
    std::string format;
};

Arguments parse(std::span<char *const> words);

}
