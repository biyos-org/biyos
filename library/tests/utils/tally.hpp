#pragma once

#include "core/bricks/brick.hpp"
#include "core/bricks/registry.hpp"
#include "core/env/env.hpp"
#include "core/options/options.hpp"

#include <array>
#include <cstddef>
#include <memory>
#include <span>
#include <string_view>
#include <vector>

namespace biyos::test
{

constexpr Option kTallyChoice{1};
constexpr Option kTallyFloor{2};

constexpr std::array kTallySpecs{
    OptionSpec{
        .id = kTallyChoice,
        .name = "tally",
        .scope = Scope::Model,
        .rule = StringRule{.default_value = "scan"},
        .doc = "The tally brick.",
        .versions = {.since = {0, 0, 1}},
    },
    OptionSpec{
        .id = kTallyFloor,
        .name = "tally_floor",
        .scope = Scope::Model,
        .rule = IntRule{.default_value = 0},
        .doc = "The value a counted entry exceeds.",
        .versions = {.since = {0, 0, 1}},
    },
};

constexpr std::array kScanOptions{kTallyFloor};

class Tally : public Brick
{
  public:
    static constexpr std::string_view kRole = "tally";
    static constexpr Option kOption = kTallyChoice;

    virtual void prepare(std::size_t most) = 0;
    virtual std::size_t count(std::span<const int> values) = 0;
};

class Scan final : public Tally
{
  public:
    explicit Scan(int floor) noexcept;

    void prepare(std::size_t most) override;
    std::size_t count(std::span<const int> values) override;

  private:
    int floor_;
};

class Sorted final : public Tally
{
  public:
    void prepare(std::size_t most) override;
    std::size_t count(std::span<const int> values) override;

  private:
    std::vector<int> work_;
};

void add_tallies(Registry &registry);
std::unique_ptr<Env> tally_env();

}
