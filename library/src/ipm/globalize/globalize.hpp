#pragma once

#include "core/bricks/brick.hpp"
#include "core/numbers.hpp"
#include "core/numeric/tolerances.hpp"
#include "core/options/options.hpp"
#include "core/timing/timer.hpp"
#include "ipm/step/step.hpp"

#include <optional>
#include <string_view>

namespace biyos::ipm
{

inline constexpr Real kBacktrack = 0.5;
inline constexpr Real kArmijo = 1e-4;

struct Noise
{
    Real theta = 0.0;
    Real phi = 0.0;
};

struct Measures
{
    Real theta = 0.0;
    Real objective = 0.0;
    Real barrier = 0.0;
    Noise noise = {};
};

Noisy phi_of(const Measures &measures, Real mu) noexcept;

struct Slope
{
    Real theta = 0.0;
    Real objective = 0.0;
    Real barrier = 0.0;
};

struct Corrected
{
    Measures measures;
    Lengths lengths;
    Real slope = 0.0;
};

class Trial
{
  public:
    Trial() = default;
    Trial(const Trial &) = delete;
    Trial &operator=(const Trial &) = delete;
    virtual ~Trial() = default;

    virtual Measures current(Real mu) = 0;
    virtual Slope slope() = 0;
    virtual Real unmoved() = 0;
    virtual Real price() = 0;
    virtual Measures at(Real alpha) = 0;
    virtual Corrected correct(Real weight, Real mu) = 0;
};

enum class Acceptance
{
    None,
    Objective,
    Feasibility,
    Equal,
};

std::string_view name_of(Acceptance acceptance) noexcept;

struct Setup
{
    Index iterations = 0;
    Real unit = 1.0;
    Real scale = 1.0;
    bool corrections = true;
};

struct Accepted
{
    Lengths lengths;
    Index trials = 0;
    Acceptance kind = Acceptance::None;
    bool along_correction = false;
    bool silent = false;
};

class Globalization : public Brick
{
  public:
    static constexpr std::string_view kRole = "globalize";
    static constexpr Option kOption = Option::IpmGlobalize;

    void prepare(const Setup &setup);
    std::optional<Accepted> accept(Trial &trial, Lengths lengths, Real mu, Timing timing);
    bool acceptable(const Measures &measures, Real mu) const;
    void augment(const Measures &measures);
    void reset();

  private:
    virtual void do_prepare(const Setup &setup) = 0;
    virtual std::optional<Accepted> do_accept(Trial &trial, Lengths lengths, Real mu) = 0;
    virtual bool do_acceptable(const Measures &measures, Real mu) const noexcept;
    virtual void do_augment(const Measures &measures);
    virtual void do_reset() noexcept = 0;

    bool prepared_ = false;
};

}
