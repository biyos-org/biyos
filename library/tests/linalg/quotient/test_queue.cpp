#include "linalg/quotient/queue.hpp"

#include "core/numbers.hpp"

#include <gtest/gtest.h>

#include <vector>

namespace
{

using biyos::Index;
using biyos::linalg::quotient::Queue;

std::vector<Index> drained(Queue &queue)
{
    std::vector<Index> nodes;
    while (!queue.empty())
    {
        nodes.push_back(queue.pop());
    }
    return nodes;
}

}

TEST(QueueTest, Order)
{
    Queue queue;
    queue.prepare(6);
    const std::vector<Index> keys{4, 1, 3, 1, 0, 3};
    for (Index node = 5; node >= 0; --node)
    {
        queue.push(node, keys[static_cast<std::size_t>(node)]);
    }
    EXPECT_EQ(drained(queue), (std::vector<Index>{4, 1, 3, 2, 5, 0}));
}

TEST(QueueTest, Remove)
{
    Queue queue;
    queue.prepare(7);
    for (Index node = 0; node < 7; ++node)
    {
        queue.push(node, 7 - node);
    }
    queue.remove(4);
    queue.remove(4);
    queue.remove(6);
    queue.remove(0);
    EXPECT_EQ(drained(queue), (std::vector<Index>{5, 3, 2, 1}));
}

TEST(QueueTest, Rise)
{
    Queue queue;
    queue.prepare(7);
    const std::vector<Index> keys{0, 5, 1, 6, 7, 2, 3};
    for (Index node = 0; node < 7; ++node)
    {
        queue.push(node, keys[static_cast<std::size_t>(node)]);
    }
    queue.remove(3);
    EXPECT_EQ(drained(queue), (std::vector<Index>{0, 2, 5, 6, 1, 4}));
}

TEST(QueueTest, Lift)
{
    Queue queue;
    queue.prepare(7);
    const std::vector<Index> keys{9, 4, 3, 6, 2, 2, 0};
    for (Index node = 0; node < 7; ++node)
    {
        queue.push(node, keys[static_cast<std::size_t>(node)]);
    }
    queue.remove(0);
    EXPECT_EQ(drained(queue), (std::vector<Index>{6, 4, 5, 2, 1, 3}));
}

TEST(QueueTest, Move)
{
    Queue queue;
    queue.prepare(7);
    for (Index node = 0; node < 7; ++node)
    {
        queue.push(node, node);
    }
    queue.move(0, 4);
    queue.move(5, 1);
    queue.move(6, 0);
    queue.move(2, 2);
    EXPECT_EQ(queue.front(), 6);
    EXPECT_EQ(drained(queue), (std::vector<Index>{6, 1, 5, 2, 3, 0, 4}));
}
