#pragma once

#include "core/numbers.hpp"
#include "core/text/text.hpp"

#include <array>
#include <cstddef>
#include <numeric>
#include <random>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace biyos::test::draws
{

struct Shape
{
    std::string_view word;
    int least;
    int most;
};

inline constexpr std::array kShapes{
    Shape{"F", 1, 3},
    Shape{"L+", 1, 3},
    Shape{"L-", 1, 3},
    Shape{"L=", 1, 3},
    Shape{"Q", 1, 4},
    Shape{"QR", 2, 4},
    Shape{"EXP", 3, 3},
    Shape{"EXP*", 3, 3},
    Shape{"@0:POW", 2, 3},
    Shape{"@0:POW*", 1, 3},
};

class Generator
{
  public:
    explicit Generator(unsigned seed) : engine_(seed) {}

    int below(int n) { return static_cast<int>(engine_() % static_cast<unsigned>(n)); }

    Real number()
    {
        if (below(4) == 0)
        {
            return 1.0;
        }
        return static_cast<Real>(below(2001) - 1000) / static_cast<Real>(below(7) + 1);
    }

  private:
    std::mt19937 engine_;
};

struct Blocks
{
    std::string text;
    int total = 0;
    int count = 0;
};

inline Blocks blocks(Generator &random)
{
    Blocks blocks;
    const int count = random.below(4) + 1;
    for (int k = 0; k < count; ++k)
    {
        const Shape &shape = kShapes[static_cast<std::size_t>(random.below(kShapes.size()))];
        const int size = shape.least + random.below(shape.most - shape.least + 1);
        blocks.text += std::string(shape.word) + " " + std::to_string(size) + "\n";
        blocks.total += size;
        ++blocks.count;
    }
    return blocks;
}

inline Blocks lone_columns(Generator &random, int size)
{
    Blocks blocks;
    for (int left = size; left > 0;)
    {
        const std::string_view word = random.below(4) == 0 ? "L+" : "F";
        const int run = random.below(left) + 1;
        blocks.text += std::string(word) + " " + std::to_string(run) + "\n";
        blocks.total += run;
        ++blocks.count;
        left -= run;
    }
    return blocks;
}

inline std::string section(std::string_view keyword, const std::vector<std::string> &lines)
{
    if (lines.empty())
    {
        return "";
    }
    std::string text = std::string(keyword) + "\n" + std::to_string(lines.size()) + "\n";
    for (const std::string &line : lines)
    {
        text += line + "\n";
    }
    return text + "\n";
}

inline std::string header(std::string_view keyword, const Blocks &blocks)
{
    return std::string(keyword) + "\n" + std::to_string(blocks.total) + " " +
           std::to_string(blocks.count) + "\n" + blocks.text + "\n";
}

inline std::vector<std::string> picked(Generator &random, int n, std::string_view prefix)
{
    std::vector<std::string> lines;
    for (int j = 0; j < n; ++j)
    {
        if (random.below(3) == 0)
        {
            lines.push_back(std::string(prefix) + std::to_string(j) + " " +
                            text_of(random.number()));
        }
    }
    return lines;
}

inline std::vector<std::string> integers(Generator &random, int n)
{
    std::vector<std::string> lines;
    for (int j = 0; j < n; ++j)
    {
        if (random.below(4) == 0)
        {
            lines.push_back(std::to_string(j));
        }
    }
    return lines;
}

inline std::vector<std::string> entries(Generator &random, int m, int n)
{
    std::vector<std::string> lines;
    for (int i = 0; i < m; ++i)
    {
        const std::vector<std::string> row = picked(random, n, std::to_string(i) + " ");
        lines.insert(lines.end(), row.begin(), row.end());
    }
    return lines;
}

inline std::vector<std::string> diagonal(Generator &random, int m)
{
    std::vector<int> order(static_cast<std::size_t>(m));
    std::iota(order.begin(), order.end(), 0);
    if (random.below(2) == 0)
    {
        std::swap(order[static_cast<std::size_t>(random.below(m))],
                  order[static_cast<std::size_t>(random.below(m))]);
    }
    std::vector<std::string> lines;
    for (int i = 0; i < m; ++i)
    {
        const int j = order[static_cast<std::size_t>(i)];
        const std::string coefficient = random.below(8) == 0 ? text_of(random.number()) : "1";
        lines.push_back(std::to_string(i) + " " + std::to_string(j) + " " + coefficient);
    }
    return lines;
}

inline std::string generated(unsigned seed)
{
    Generator random(seed);
    const bool lone = random.below(3) == 0;
    const Blocks rows = blocks(random);
    const Blocks columns = lone ? lone_columns(random, rows.total) : blocks(random);
    const int n = columns.total;
    const int m = rows.total;
    std::string text = "VER\n3\n\nPOWCONES\n1 2\n2\n0.25\n0.5\n\nPOW*CONES\n1 1\n1\n3\n\n";
    text += random.below(2) == 0 ? "OBJSENSE\nMIN\n\n" : "OBJSENSE\nMAX\n\n";
    text += header("VAR", columns);
    text += section("INT", integers(random, n));
    text += header("CON", rows);
    text += section("OBJACOORD", picked(random, n, ""));
    if (random.below(2) == 0)
    {
        text += "OBJBCOORD\n" + text_of(random.number()) + "\n\n";
    }
    if (lone)
    {
        return text + section("ACOORD", diagonal(random, m));
    }
    text += section("ACOORD", entries(random, m, n));
    text += section("BCOORD", picked(random, m, ""));
    return text;
}

}
