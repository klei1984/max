/* Copyright (c) 2026 M.A.X. Port Team
 *
 * Permission is hereby granted, free of charge, to any person obtaining a copy
 * of this software and associated documentation files (the "Software"), to deal
 * in the Software without restriction, including without limitation the rights
 * to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
 * copies of the Software, and to permit persons to whom the Software is
 * furnished to do so, subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in all
 * copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
 * AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
 * OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
 * SOFTWARE.
 */

#include "net_node.hpp"

#include <gtest/gtest.h>

static const std::string NetNodeTest_LongName = "Командир Первой Гвардейской!!";

TEST(NetNodeTest, KeepsItsNodes) {
    NetNodeArray nodes;

    for (uint16_t i = 0; i < 20; ++i) {
        nodes.Add({i, {1, i}, NetNodeTest_LongName + std::to_string(i), false});
    }

    ASSERT_EQ(nodes.GetCount(), 20u);

    for (uint16_t i = 0; i < 20; ++i) {
        ASSERT_NE(nodes.Find(i), nullptr);
        EXPECT_EQ(nodes.Find(i), nodes[i]);
        EXPECT_EQ(nodes.Find(NetAddress{1, i}), nodes[i]);
        EXPECT_EQ(nodes[i]->name, NetNodeTest_LongName + std::to_string(i));
    }

    EXPECT_EQ(nodes[20], nullptr);
    EXPECT_EQ(nodes.Find(20), nullptr);
    EXPECT_EQ(nodes.Find(NetAddress{2, 0}), nullptr);
}

TEST(NetNodeTest, ReplacesANodeWithTheSameAddressOrNumber) {
    NetNodeArray nodes;

    nodes.Add({1, {1, 1}, "first", false});
    nodes.Add({2, {1, 2}, "second", false});

    nodes.Add({3, {1, 1}, "same address", true});
    nodes.Add({2, {1, 4}, "same number", false});

    ASSERT_EQ(nodes.GetCount(), 2u);
    EXPECT_EQ(nodes[0]->entity_id, 3);
    EXPECT_EQ(nodes[0]->name, "same address");
    EXPECT_TRUE(nodes[0]->is_host);
    EXPECT_EQ(nodes[1]->address.port, 4);
    EXPECT_EQ(nodes[1]->name, "same number");
}

TEST(NetNodeTest, RemovesOneNode) {
    NetNodeArray nodes;

    nodes.Add({1, {1, 1}, "first", false});
    nodes.Add({2, {1, 2}, NetNodeTest_LongName, false});
    nodes.Add({3, {1, 3}, "third", false});

    nodes.Remove(1);
    nodes.Remove(9);

    ASSERT_EQ(nodes.GetCount(), 2u);
    EXPECT_EQ(nodes[0]->name, NetNodeTest_LongName);
    EXPECT_EQ(nodes[1]->name, "third");

    nodes.Clear();

    EXPECT_EQ(nodes.GetCount(), 0u);
    EXPECT_EQ(nodes.Find(2), nullptr);
}
