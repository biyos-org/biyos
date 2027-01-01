#pragma once

#include "biyos/biyos.h"
#include "core/env/check.hpp"
#include "core/env/pool.hpp"
#include "core/events/stream.hpp"
#include "core/numbers.hpp"
#include "core/options/lookup.hpp"
#include "core/timing/timer.hpp"
#include "expr/evaluation/hessian/elements.hpp"
#include "expr/evaluation/hessian/hessian.hpp"
#include "expr/evaluation/threads/team.hpp"
#include "expr/sparsity/reach.hpp"
#include "expr/tape/tape.hpp"
#include "model/evaluation/differences/differences.hpp"
#include "model/evaluation/differences/patterns.hpp"
#include "model/evaluation/layout.hpp"
#include "model/expressions/callbacks.hpp"
#include "model/model.hpp"

#include <cstddef>
#include <span>
#include <string_view>
#include <vector>

namespace biyos::evaluation
{

struct Point
{
    std::span<const Real> x;
    std::span<const Real> w;
    std::span<const Real> v;
};

enum class Outputs
{
    Checked,
    Unchecked,
};

struct Program
{
    std::vector<differences::Pairs> pairs;
    std::vector<differences::Plan> plans;
    std::vector<Index> rooted;
    std::vector<Offset> roots;
    Tape tape;
    Layout layout;
    std::vector<Real> linear;
    Entries entries;
    Hessian hessian;
};

}

namespace biyos
{

class Evaluation
{
  public:
    using Point = evaluation::Point;
    using Outputs = evaluation::Outputs;

    Evaluation(const Model &model, Stream stream, Pool &pool);

    const Pattern &jacobian_pattern() const noexcept;
    const Lower &hessian_pattern() const noexcept;

    void refresh();
    void values(const Lookup &lookup,
                std::span<const Real> x,
                std::span<Real> f,
                Outputs outputs = Outputs::Checked);
    void jacobian(const Lookup &lookup,
                  std::span<const Real> x,
                  std::span<Real> g,
                  Outputs outputs = Outputs::Checked);
    void hessian(const Lookup &lookup,
                 const Point &point,
                 std::span<Real> h,
                 Outputs outputs = Outputs::Checked);
    void product(const Lookup &lookup, const Point &point, std::span<Real> hv);

  private:
    static void check(std::string_view argument, std::size_t size, std::size_t wanted);
    void check(std::span<const Real> x) const;
    void fit(const Lookup &lookup);
    Checker checker_of(const Lookup &lookup, Outputs outputs) const;
    void weigh(std::span<const Real> w);
    Request request(Index callback, const Point &point) noexcept;
    std::span<const Real> covered(const Callback &callback, std::span<const Real> w);
    void term_function(std::span<const Real> x, std::span<Real> f) const;
    void term_jacobian(std::span<const Real> x, std::span<Real> g) const;
    void evaluate_function(const Checker &checker, const Point &point, std::span<Real> f);
    void evaluate_jacobian(const Lookup &lookup,
                           const Checker &checker,
                           const Point &point,
                           std::span<Real> g);
    void term_hessian(std::span<const Real> w, std::span<Real> h) const;
    void term_hessian_product(const Point &point, std::span<Real> hv) const;
    void evaluate_hessian(const Lookup &lookup,
                          const Checker &checker,
                          const Point &point,
                          std::span<Real> h);
    void evaluate_hessian_product(const Lookup &lookup, const Point &point, std::span<Real> hv);
    void multiply(Index c, std::span<const Real> v, std::span<Real> hv) const noexcept;
    void product_of(const Lookup &lookup,
                    const Checker &checker,
                    const Request &request,
                    std::span<Real> out);
    differences::Input input(const Lookup &lookup, const Checker &checker, const Request &request);

    const Model &model_;
    Stream stream_;
    Pool &pool_;
    evaluation::Program program_;
    Team team_;
    std::vector<Real> values_;
    std::vector<Real> gradients_;
    std::vector<Real> out_;
    std::vector<Real> weights_;
    std::vector<Real> covered_;
    std::vector<Real> point_;
    std::vector<Real> direction_;
    differences::Workspace work_;
    TimingTree tree_;
};

}
