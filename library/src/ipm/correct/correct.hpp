#pragma once

#include "core/bricks/brick.hpp"
#include "core/numbers.hpp"
#include "core/options/options.hpp"
#include "ipm/kkt/kkt.hpp"
#include "linalg/dense/inertia.hpp"
#include "linalg/factor/factor.hpp"

#include <optional>
#include <string_view>

namespace biyos::ipm
{

class Correction : public Brick
{
  public:
    static constexpr std::string_view kRole = "correct";
    static constexpr Option kOption = Option::IpmCorrect;

    void prepare(const linalg::LinearSolver::Capabilities &capabilities, bool definite);
    bool accepts(const linalg::Report &report, const linalg::Inertia &expected) const noexcept;
    static bool singular(const linalg::Report &report) noexcept;
    virtual Delta first(Real mu, Real rows) noexcept = 0;
    virtual std::optional<Delta> retry(const linalg::Report &report,
                                       const linalg::Inertia &expected,
                                       Real mu) noexcept = 0;
    virtual std::optional<Delta> stronger(Real mu) noexcept = 0;
    virtual Delta retained(Delta delta) const noexcept = 0;
    virtual void remember() noexcept {}
    virtual void recall() noexcept {}

  private:
    virtual void do_prepare(const linalg::LinearSolver::Capabilities &, bool) {}

    bool blind_ = false;
};

}
