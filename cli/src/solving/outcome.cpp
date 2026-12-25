#include "solving/outcome.hpp"

#include "errors.hpp"
#include "solving/text.hpp"

#include <cstddef>
#include <cstdio>
#include <string>

namespace biyos::cli
{

namespace
{

void print_line(const char *key, const std::string &value)
{
    std::printf("%s %s\n", key, value.c_str());
}

std::string test_name(const BIYOS_result *res, BIYOS_index idx)
{
    std::size_t len = 0;
    ensure(BIYOS_getrestestname(res, idx, 0, nullptr, &len));
    std::string name(len + 1, '\0');
    ensure(BIYOS_getrestestname(res, idx, name.size(), name.data(), &len));
    name.resize(len);
    return name;
}

void print_test(const BIYOS_result *res, BIYOS_index idx)
{
    BIYOS_int verdict = 0;
    BIYOS_real val = 0.0;
    BIYOS_real tol = 0.0;
    ensure(BIYOS_getrestest(res, idx, nullptr, &verdict, &val, nullptr, nullptr, nullptr, &tol));
    std::printf("test %s %s %s %s\n",
                test_name(res, idx).c_str(),
                verdict_name(verdict).c_str(),
                number_text(val).c_str(),
                number_text(tol).c_str());
}

}

void print_outcome(const BIYOS_result *res)
{
    BIYOS_real objective = 0.0;
    ensure(BIYOS_getresobj(res, &objective));
    print_line("termination", termination_name(BIYOS_getrestrm(res)));
    print_line("primal", status_name(BIYOS_getresprim(res)));
    print_line("dual", status_name(BIYOS_getresdual(res)));
    print_line("claim", claim_name(BIYOS_getresclm(res)));
    print_line("fit", fit_name(BIYOS_getresfit(res)));
    print_line("objective", number_text(objective));
    const BIYOS_index n = BIYOS_getnrestest(res);
    for (BIYOS_index idx = 0; idx < n; ++idx)
    {
        print_test(res, idx);
    }
}

}
