#include "biyos/biyos.h"

#include "capi/solve/result.hpp"
#include "capi/utils/arrays.hpp"
#include "capi/utils/text.hpp"
#include "core/env/error.hpp"
#include "core/numbers.hpp"
#include "core/stopping/stopping.hpp"
#include "solver/result.hpp"

#include <cstddef>
#include <string>
#include <vector>

using biyos::Error;
using biyos::ErrorKind;
using biyos::Index;
using biyos::to_index;
using biyos::to_size;
using biyos::capi::guarded;
using biyos::capi::write_text;
using biyos::capi::write_value;
using biyos::solver::Result;
using biyos::stopping::Check;

namespace
{

const Check &test_of(const Result &result, Index idx)
{
    const std::vector<Check> &checks = result.report.checks;
    if (idx < 0 || idx >= to_index(checks.size()))
    {
        throw Error(ErrorKind::InvalidArgument, "test " + std::to_string(idx), "unknown");
    }
    return checks[to_size(idx)];
}

void get_test(const Result &result,
              Index idx,
              BIYOS_int *knd,
              BIYOS_int *vrd,
              BIYOS_real *val,
              BIYOS_real *scale,
              BIYOS_real *atol,
              BIYOS_real *rtol,
              BIYOS_real *tol)
{
    const Check &check = test_of(result, idx);
    write_value(static_cast<BIYOS_int>(check.kind), knd);
    write_value(static_cast<BIYOS_int>(check.verdict), vrd);
    write_value(check.value, val);
    write_value(check.scale, scale);
    write_value(check.absolute, atol);
    write_value(check.relative, rtol);
    write_value(check.threshold, tol);
}

void get_name(const Result &result, Index idx, std::size_t cap, char *buf, std::size_t *len)
{
    write_text(test_of(result, idx).name, cap, buf, len);
}

}

BIYOS_index BIYOS_getnrestest(const BIYOS_result *res)
{
    return res == nullptr ? 0 : to_index(res->core.report.checks.size());
}

BIYOS_status BIYOS_getrestest(const BIYOS_result *res,
                              BIYOS_index idx,
                              BIYOS_int *knd,
                              BIYOS_int *vrd,
                              BIYOS_real *val,
                              BIYOS_real *scale,
                              BIYOS_real *atol,
                              BIYOS_real *rtol,
                              BIYOS_real *tol)
{
    return guarded<get_test>(res, idx, knd, vrd, val, scale, atol, rtol, tol);
}

BIYOS_status BIYOS_getrestestname(const BIYOS_result *res,
                                  BIYOS_index idx,
                                  size_t cap,
                                  char *buf,
                                  size_t *len)
{
    return guarded<get_name>(res, idx, cap, buf, len);
}
