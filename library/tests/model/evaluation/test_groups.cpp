#include "core/numbers.hpp"
#include "model/evaluation/differences/groups.hpp"
#include "model/expressions/callbacks.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>
#include <set>
#include <utility>
#include <vector>

namespace
{

using biyos::Index;
using biyos::IndexPair;
using biyos::Offset;
using biyos::differences::Group;
using biyos::differences::Grouping;
using biyos::differences::hessian_groups;
using biyos::differences::jacobian_groups;
using biyos::differences::Read;

constexpr std::size_t kSize = 7;

std::vector<IndexPair> tridiagonal()
{
    std::vector<IndexPair> pairs;
    for (Index row = 0; row < static_cast<Index>(kSize); ++row)
    {
        for (Index column = (std::max)(0, row - 1);
             column <= (std::min)(static_cast<Index>(kSize) - 1, row + 1);
             ++column)
        {
            pairs.push_back({.row = row, .column = column});
        }
    }
    return pairs;
}

std::vector<IndexPair> arrow(bool flipped)
{
    std::vector<IndexPair> pairs{{.row = 0, .column = 0}};
    for (Index k = 1; k < static_cast<Index>(kSize); ++k)
    {
        pairs.push_back(flipped ? IndexPair{.row = k, .column = 0}
                                : IndexPair{.row = 0, .column = k});
        pairs.push_back({.row = k, .column = k});
    }
    return pairs;
}

std::vector<int> reads_per_entry(const Grouping &grouping, std::size_t entries)
{
    std::vector<int> counts(entries, 0);
    for (const Group &group : grouping.groups)
    {
        for (const Read &read : group.reads)
        {
            ++counts[static_cast<std::size_t>(read.entry)];
        }
    }
    return counts;
}

bool touches(const std::set<std::pair<Index, Index>> &pattern, Index row, Index column)
{
    return pattern.contains({row, column}) || pattern.contains({column, row});
}

std::size_t sharing(const std::set<std::pair<Index, Index>> &pattern, const Group &group, Index row)
{
    std::size_t count = 0;
    for (const Index column : group.columns)
    {
        count += touches(pattern, row, column) ? 1U : 0U;
    }
    return count;
}

std::set<std::pair<Index, Index>> set_of(const std::vector<IndexPair> &pairs)
{
    std::set<std::pair<Index, Index>> pattern;
    for (const IndexPair &pair : pairs)
    {
        pattern.insert({pair.row, pair.column});
    }
    return pattern;
}

void expect_direct(const Grouping &grouping, const std::vector<IndexPair> &pairs)
{
    const std::set<std::pair<Index, Index>> pattern = set_of(pairs);
    for (const Group &group : grouping.groups)
    {
        for (const Read &read : group.reads)
        {
            const IndexPair &pair = pairs[static_cast<std::size_t>(read.entry)];
            EXPECT_EQ(std::minmax(read.row, read.column), std::minmax(pair.row, pair.column));
            EXPECT_TRUE(std::ranges::find(group.columns, read.column) != group.columns.end());
            EXPECT_EQ(sharing(pattern, group, read.row), 1U) << read.row << ", " << read.column;
        }
    }
}

TEST(GroupTest, Tridiagonal)
{
    const std::vector<IndexPair> pairs = tridiagonal();
    const Grouping grouping = jacobian_groups(pairs, kSize, kSize);
    EXPECT_EQ(grouping.groups.size(), 3U);
    EXPECT_EQ(grouping.longest, 3);
    EXPECT_EQ(reads_per_entry(grouping, pairs.size()), std::vector<int>(pairs.size(), 1));
    for (const Group &group : grouping.groups)
    {
        for (const Read &read : group.reads)
        {
            const IndexPair &pair = pairs[static_cast<std::size_t>(read.entry)];
            EXPECT_EQ(pair.row, read.row);
            EXPECT_EQ(pair.column, read.column);
        }
    }
}

TEST(GroupTest, Columns)
{
    const std::vector<IndexPair> pairs = tridiagonal();
    const Grouping grouping = jacobian_groups(pairs, kSize, kSize);
    const std::set<std::pair<Index, Index>> pattern = set_of(pairs);
    for (const Group &group : grouping.groups)
    {
        for (const Read &read : group.reads)
        {
            std::size_t count = 0;
            for (const Index column : group.columns)
            {
                count += pattern.contains({read.row, column}) ? 1U : 0U;
            }
            EXPECT_EQ(count, 1U);
        }
    }
}

TEST(GroupTest, Arrow)
{
    for (const bool flipped : {false, true})
    {
        const std::vector<IndexPair> pairs = arrow(flipped);
        const Grouping grouping = hessian_groups(pairs, kSize);
        EXPECT_EQ(grouping.groups.size(), 2U);
        EXPECT_EQ(grouping.longest, static_cast<Index>(kSize));
        EXPECT_EQ(reads_per_entry(grouping, pairs.size()), std::vector<int>(pairs.size(), 1));
        expect_direct(grouping, pairs);
    }
}

TEST(GroupTest, Hollow)
{
    std::vector<IndexPair> pairs;
    for (Index k = 1; k < static_cast<Index>(kSize); ++k)
    {
        pairs.push_back({.row = 0, .column = k});
    }
    const Grouping grouping = hessian_groups(pairs, kSize);
    EXPECT_EQ(grouping.groups.size(), 1U);
    EXPECT_EQ(reads_per_entry(grouping, pairs.size()), std::vector<int>(pairs.size(), 1));
    expect_direct(grouping, pairs);
}

TEST(GroupTest, Full)
{
    std::vector<IndexPair> pairs;
    for (Index row = 0; row < static_cast<Index>(kSize); ++row)
    {
        for (Index column = 0; column <= row; ++column)
        {
            pairs.push_back({.row = row, .column = column});
        }
    }
    pairs.push_back({.row = 0, .column = 1});
    const Grouping grouping = hessian_groups(pairs, kSize);
    EXPECT_EQ(grouping.groups.size(), kSize);
    for (const Group &group : grouping.groups)
    {
        EXPECT_EQ(group.columns.size(), 1U);
    }
    EXPECT_EQ(reads_per_entry(grouping, pairs.size()), std::vector<int>(pairs.size(), 1));
    expect_direct(grouping, pairs);
}

TEST(GroupTest, Repeated)
{
    const std::vector<IndexPair> pairs{{.row = 0, .column = 1},
                                       {.row = 1, .column = 0},
                                       {.row = 0, .column = 1},
                                       {.row = 1, .column = 1}};
    const Grouping jacobian = jacobian_groups(pairs, 2, 2);
    EXPECT_EQ(reads_per_entry(jacobian, pairs.size()), (std::vector{1, 1, 0, 1}));
    const std::vector<IndexPair> symmetric{{.row = 0, .column = 1},
                                           {.row = 1, .column = 1},
                                           {.row = 0, .column = 1}};
    const Grouping hessian = hessian_groups(symmetric, 2);
    EXPECT_EQ(reads_per_entry(hessian, symmetric.size()), (std::vector{1, 1, 0}));
}

TEST(GroupTest, Unread)
{
    const std::vector<IndexPair> pairs{{.row = 0, .column = 2}, {.row = 1, .column = 2}};
    const Grouping grouping = jacobian_groups(pairs, 2, 4);
    ASSERT_EQ(grouping.groups.size(), 1U);
    EXPECT_EQ(grouping.groups[0].columns, std::vector<Index>{2});
    EXPECT_EQ(grouping.longest, 1);
    const Grouping none = jacobian_groups({}, 2, 4);
    EXPECT_TRUE(none.groups.empty());
    EXPECT_EQ(none.longest, 0);
}

}
