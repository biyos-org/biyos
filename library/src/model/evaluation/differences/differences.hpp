#pragma once

#include "core/env/check.hpp"
#include "core/numbers.hpp"
#include "model/evaluation/differences/patterns.hpp"
#include "model/evaluation/differences/steps.hpp"
#include "model/expressions/callbacks.hpp"
#include "model/model.hpp"

#include <cstddef>
#include <span>
#include <vector>

namespace biyos::differences
{

struct Input
{
    const Checker &checker;
    const Callback &callback;
    const Request &request;
    Scheme scheme;
    Bounds bounds;
};

struct Sizes
{
    std::size_t inputs;
    std::size_t outputs;
    std::size_t entries;
};

struct Workspace
{
    explicit Workspace(const Sizes &sizes);

    std::vector<Real> point;
    std::vector<Step> steps;
    std::vector<Real> lower;
    std::vector<Real> upper;
    std::vector<Real> raw;
    std::vector<Real> base;
    std::vector<Real> first;
    std::vector<Real> second;
};

Sizes sizes_of(const Model &model, std::span<const Plan> plans);
Bounds bounds_of(const Model &model, const Callback &callback, Workspace &work);
void jacobian(const Input &input, const Plan &plan, Workspace &work, std::span<Real> out);
void hessian(const Input &input, const Plan &plan, Workspace &work, std::span<Real> out);
void product(const Input &input, const Plan &plan, Workspace &work, std::span<Real> out);

}
