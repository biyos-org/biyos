#include "solving/sol.hpp"

#include "errors.hpp"

#include <cstdio>
#include <fstream>
#include <string>

namespace biyos::cli
{

void write_sol(const BIYOS_model *mdl, const BIYOS_result *res, const std::string &path)
{
    ensure(BIYOS_writesol(res, mdl, path.c_str()));
    std::ifstream file(path);
    std::string message;
    std::getline(file, message);
    std::printf("%s\n", message.c_str());
}

}
