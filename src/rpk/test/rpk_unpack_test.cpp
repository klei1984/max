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

#include "rpk_unpack.hpp"

#include <gtest/gtest.h>

#include <string>
#include <vector>

#include "rpk_pack.hpp"
#include "rpk_test_files.hpp"

static std::vector<uint8_t> ToBytes(const std::string& text) { return std::vector<uint8_t>(text.begin(), text.end()); }

static std::vector<uint8_t> MakeParts() {
    std::vector<uint8_t> resource;
    std::string error;

    EXPECT_TRUE(Rpk::PackParts({{"index", ToBytes("[]")}, {"sixteen_letters_", ToBytes("long name")}}, resource, error))
        << error;

    return resource;
}

TEST(RpkUnpack, ReadsEachPartAlone) {
    const std::vector<uint8_t> resource = MakeParts();
    const std::vector<Rpk::PartEntry> table = Rpk::ReadPartTable(resource);

    ASSERT_EQ(table.size(), 2u);
    EXPECT_EQ(table[0].name, "index");
    EXPECT_EQ(table[0].offset, Rpk::PartCountSize + 2 * Rpk::PartEntrySize);
    EXPECT_EQ(table[1].name, "sixteen_letters_");
    EXPECT_EQ(table[1].offset + table[1].size, resource.size());

    EXPECT_EQ(ToText(Rpk::UnpackPart(resource, "index")), "[]");
    EXPECT_EQ(ToText(Rpk::UnpackPart(resource, "sixteen_letters_")), "long name");
    EXPECT_TRUE(Rpk::UnpackPart(resource, "sixteen").empty());
}

TEST(RpkUnpack, DamagedPartsAreEmpty) {
    std::vector<uint8_t> resource = MakeParts();

    resource.back() ^= 0x01;
    EXPECT_FALSE(Rpk::UnpackPart(resource, "index").empty());
    EXPECT_TRUE(Rpk::UnpackPart(resource, "sixteen_letters_").empty());

    resource.pop_back();
    EXPECT_TRUE(Rpk::ReadPartTable(resource).empty());

    resource = MakeParts();
    resource[3] ^= 0x01;
    EXPECT_TRUE(Rpk::ReadPartTable(resource).empty());

    EXPECT_TRUE(Rpk::ReadPartTable({}).empty());
    EXPECT_TRUE(Rpk::ReadPartTable({0, 0, 0}).empty());
}

TEST(RpkUnpack, PartsNeedANameAndContent) {
    std::vector<uint8_t> resource;
    std::string error;

    EXPECT_FALSE(Rpk::PackParts({{"", ToBytes("a")}}, resource, error));
    EXPECT_FALSE(Rpk::PackParts({{"seventeen_letters", ToBytes("a")}}, resource, error));
    EXPECT_FALSE(Rpk::PackParts({{"empty", {}}}, resource, error));
}
