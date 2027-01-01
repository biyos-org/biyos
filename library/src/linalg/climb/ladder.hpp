#pragma once

#include "core/numbers.hpp"
#include "linalg/numeric/pass.hpp"
#include "linalg/symbolic/merge.hpp"

#include <optional>

namespace biyos::linalg
{

class Ladder
{
  public:
    static constexpr Real kLimit = 0.01;

    void prepare(const symbolic::Load &planned) noexcept;
    void serve(Index sides, Offset solves) noexcept;
    void weigh(const symbolic::Load &strict) noexcept;
    void climbed(Offset work, bool trusted) noexcept;

    Offset price() const noexcept;
    numeric::Quota quota() const noexcept;
    bool dear() const noexcept;

    static std::optional<Real> first(Real u) noexcept;
    static Index corrections(Real drift) noexcept;
    std::optional<Real> next(Real weak, std::optional<Real> drift, Real u) noexcept;

  private:
    struct Mean
    {
        Offset sum = 0;
        Index count = 0;

        void add(Offset work, Index times = 1) noexcept;
        Offset of(Offset unseen) const noexcept;
    };

    Offset sides() const noexcept;
    Offset climb(Offset sides) const noexcept;
    Offset stake() const noexcept;
    Offset gain(Offset sides) const noexcept;
    Offset patience() const noexcept;

    symbolic::Load planned_;
    symbolic::Load strict_;
    Offset excess_ = 0;
    Offset waste_ = 0;
    Mean good_;
    Mean bad_;
    Mean side_;
    Mean asked_;
    Index streak_ = 0;
    Index overruns_ = 0;
    bool trusted_ = false;
    bool weak_ = false;
    std::optional<Real> before_;
    std::optional<Real> fall_;
};

}
