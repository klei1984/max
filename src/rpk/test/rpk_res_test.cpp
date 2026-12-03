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

#include "rpk_res.hpp"

#include <gtest/gtest.h>

#include <string>
#include <vector>

#include "rpk_test_files.hpp"

static Rpk::ResEntry MakeEntry(const std::string& name, const std::string& text) {
    return Rpk::ResEntry{name, std::vector<uint8_t>(text.begin(), text.end())};
}

static uint32_t GetInt32(const std::vector<uint8_t>& image, const size_t offset) {
    return image[offset] | (image[offset + 1] << 8) | (image[offset + 2] << 16) | (image[offset + 3] << 24);
}

TEST(RpkRes, LayoutHasHeaderDataAndSortedDirectoryOnly) {
    std::vector<uint8_t> image;
    std::string error;

    ASSERT_TRUE(Rpk::BuildRes({MakeEntry("ZULU", "zz"), MakeEntry("ALPHA", "aaa")}, image, error)) << error;

    EXPECT_EQ(std::string(image.begin(), image.begin() + 4), "RES0");

    const uint32_t directory_offset = GetInt32(image, 4);
    const uint32_t directory_size = GetInt32(image, 8);

    EXPECT_EQ(directory_offset, Rpk::ResHeaderSize + 5);
    EXPECT_EQ(directory_size, 2 * Rpk::ResIndexSize);
    EXPECT_EQ(image.size(), directory_offset + directory_size);

    EXPECT_EQ(std::string(image.begin() + 12, image.begin() + 17), "aaazz");

    const std::vector<uint8_t> first_tag(image.begin() + directory_offset, image.begin() + directory_offset + 8);
    const std::vector<uint8_t> expected_tag = {'A', 'L', 'P', 'H', 'A', 0, 0, 0};

    EXPECT_EQ(first_tag, expected_tag);
    EXPECT_EQ(GetInt32(image, directory_offset + 8), 12u);
    EXPECT_EQ(GetInt32(image, directory_offset + 12), 3u);
    EXPECT_EQ(GetInt32(image, directory_offset + 16 + 8), 15u);
    EXPECT_EQ(GetInt32(image, directory_offset + 16 + 12), 2u);
}

TEST(RpkRes, ParseReturnsWhatWasBuilt) {
    std::vector<uint8_t> image;
    std::vector<Rpk::ResEntry> entries;
    std::string error;

    ASSERT_TRUE(Rpk::BuildRes({MakeEntry("FULLNAME", "12345678"), MakeEntry("E", "")}, image, error)) << error;
    ASSERT_TRUE(Rpk::ParseRes(image, entries, error)) << error;

    ASSERT_EQ(entries.size(), 2u);
    EXPECT_EQ(entries[0].name, "E");
    EXPECT_TRUE(entries[0].data.empty());
    EXPECT_EQ(entries[1].name, "FULLNAME");
    EXPECT_EQ(ToText(entries[1].data), "12345678");
}

TEST(RpkRes, BuildRejectsBadNames) {
    std::vector<uint8_t> image;
    std::string error;

    EXPECT_FALSE(Rpk::BuildRes({MakeEntry("", "x")}, image, error));
    EXPECT_FALSE(Rpk::BuildRes({MakeEntry("NINECHARS", "x")}, image, error));
    EXPECT_FALSE(Rpk::BuildRes({MakeEntry("TWICE", "x"), MakeEntry("TWICE", "y")}, image, error));
    EXPECT_NE(error.find("TWICE"), std::string::npos);
}

TEST(RpkRes, ParseRejectsDamagedFiles) {
    std::vector<uint8_t> image;
    std::vector<Rpk::ResEntry> entries;
    std::string error;

    ASSERT_TRUE(Rpk::BuildRes({MakeEntry("NAME", "data")}, image, error)) << error;

    std::vector<uint8_t> bad_magic = image;

    bad_magic[3] = '1';
    EXPECT_FALSE(Rpk::ParseRes(bad_magic, entries, error));

    std::vector<uint8_t> truncated = image;

    truncated.pop_back();
    EXPECT_FALSE(Rpk::ParseRes(truncated, entries, error));

    std::vector<uint8_t> bad_size = image;

    bad_size[image.size() - 4] = 0xFF;
    EXPECT_FALSE(Rpk::ParseRes(bad_size, entries, error));

    EXPECT_FALSE(Rpk::ParseRes({'R', 'E', 'S'}, entries, error));
}

TEST(RpkRes, FilesRoundTrip) {
    TempDir dir;
    std::vector<uint8_t> data;
    std::string error;
    const std::vector<uint8_t> bytes = {0, 1, 2, 0xFF, '\r', '\n'};

    ASSERT_TRUE(Rpk::WriteFile(dir.Path() / "bytes", bytes, error)) << error;
    ASSERT_TRUE(Rpk::ReadFile(dir.Path() / "bytes", data, error)) << error;
    EXPECT_EQ(data, bytes);

    EXPECT_FALSE(Rpk::ReadFile(dir.Path() / "missing", data, error));
    EXPECT_NE(error.find("missing"), std::string::npos);
}
