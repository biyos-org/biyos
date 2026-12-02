#pragma once

#include "biyos/biyos.h"
#include "core/env/env.hpp"
#include "linalg/factor/factor.hpp"

#include <cstddef>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace biyos::test
{

struct Script
{
    std::string failing;
    int code = 0;
    BIYOS_mask flags = 0;
    BIYOS_factorrep report{.size = 0,
                           .zeroidx = nullptr,
                           .clm = BIYOS_FACTORCLM_EXACT,
                           .npos = 3,
                           .nneg = 0,
                           .nzero = 0,
                           .rank = 3,
                           .perturbed = 0,
                           .delayed = 0};
    std::vector<BIYOS_index> zeros;
    std::size_t seen = 0;
    std::vector<BIYOS_offset> counts;
    std::vector<BIYOS_int> signs;
    bool hinted = false;
    std::vector<BIYOS_index> widths;
    int made = 0;
    int freed = 0;
};

inline constexpr const char *kUser = "user";

BIYOS_factor scripted_table();
BIYOS_factor older_table();
BIYOS_status added(biyos::Env &env, const BIYOS_factor *table, Script &script);
std::unique_ptr<linalg::LinearSolver> made(const biyos::Env &env);

}
