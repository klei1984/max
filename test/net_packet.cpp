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

#include "net_packet.hpp"

#include <gtest/gtest.h>

TEST(NetPacketTest, ReadsWhatItTook) {
    const std::vector<std::string> names{"Командир", "", "Őrszem"};
    NetPacket packet;
    uint16_t number{0};
    std::string name;
    std::string empty{"old"};
    std::vector<std::string> names_read{"old"};

    packet << static_cast<uint16_t>(4660);
    packet << names[0];
    packet << names[1];
    packet << names;

    packet >> number;
    packet >> name;
    packet >> empty;
    packet >> names_read;

    EXPECT_EQ(number, 4660);
    EXPECT_EQ(name, names[0]);
    EXPECT_EQ(empty, "");
    EXPECT_EQ(names_read, names);
    EXPECT_EQ(packet.GetDataSize(), 0);
    EXPECT_FALSE(packet.IsMalformed());
}

TEST(NetPacketTest, RefusesATextThatIsLongerThanThePacket) {
    NetPacket packet;
    std::string text{"old"};

    packet << static_cast<uint32_t>(6);
    packet.Write("short", 5);
    packet >> text;

    EXPECT_EQ(text, "");
    EXPECT_TRUE(packet.IsMalformed());
}

TEST(NetPacketTest, RefusesATextOverTheLimit) {
    const std::string longest(NetPacket::MaximumStringLength, 'a');
    NetPacket packet;
    std::string text;

    packet << longest;
    packet << longest + "a";

    packet >> text;

    EXPECT_EQ(text, longest);
    EXPECT_FALSE(packet.IsMalformed());

    packet >> text;

    EXPECT_EQ(text, "");
    EXPECT_TRUE(packet.IsMalformed());
}

TEST(NetPacketTest, StaysMalformed) {
    NetPacket packet;
    uint32_t number{7};
    uint8_t rest{7};

    packet << static_cast<uint8_t>(1);
    packet >> number;

    EXPECT_EQ(number, 0u);
    EXPECT_TRUE(packet.IsMalformed());

    packet >> rest;

    EXPECT_EQ(rest, 1);
    EXPECT_TRUE(packet.IsMalformed());
}
