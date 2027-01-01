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

        void add(Offset cost) noexcept;
        Offset of(Offset unseen) const noexcept;
    };

    struct Recent
    {
        std::optional<Offset> last;
        std::optional<Offset> before;

        void add(Offset cost) noexcept;
        Offset mean(Offset unseen) const noexcept;
    };

    Offset sides() const noexcept;
    Offset climb() const noexcept;
    Offset stake() const noexcept;
    Offset gain() const noexcept;
    Offset patience() const noexcept;

    symbolic::Load planned_;
    symbolic::Load strict_;
    Offset work_ = 0;
    Offset waste_ = 0;
    Recent good_;
    Recent bad_;
    Recent side_;
    Mean asked_;
    Index streak_ = 0;
    Index overruns_ = 0;
    Index losses_ = 0;
    bool trusted_ = false;
    bool weak_ = false;
    std::optional<Real> before_;
    std::optional<Real> fall_;
};

}
