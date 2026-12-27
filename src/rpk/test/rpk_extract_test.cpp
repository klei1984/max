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

#include "rpk_extract.hpp"

#include <gtest/gtest.h>

#include <string>
#include <utility>
#include <vector>

#include "rpk_pack.hpp"
#include "rpk_test_files.hpp"

static std::vector<uint8_t> ToBytes(const std::string& text) { return std::vector<uint8_t>(text.begin(), text.end()); }

static Rpk::ResEntry MakeParts(const std::vector<std::pair<std::string, std::string>>& contents) {
    std::vector<Rpk::Part> parts;
    Rpk::ResEntry resource{"PARTS", {}};
    std::string error;

    for (const auto& [name, text] : contents) {
        parts.push_back({name, ToBytes(text)});
    }

    EXPECT_TRUE(Rpk::PackParts(parts, resource.data, error)) << error;

    return resource;
}

static Rpk::ResEntry MakeOnePiece(const std::string& text) {
    Rpk::ResEntry resource{"PIECE", {}};
    std::string error;

    EXPECT_TRUE(Rpk::PackEncoded(ToBytes(text), resource.data, error)) << error;

    return resource;
}

TEST(RpkExtract, PartsBecomeFilesInAFolder) {
    const TempDir dir;
    const Rpk::ResEntry resource =
        MakeParts({{"index", R"([{"tag": "en_us"}])"}, {"en_us", R"({"messages": {}})"}, {"shared", "\x01\x02"}});
    std::string error;

    ASSERT_TRUE(Rpk::ExtractContent(resource, dir.Path() / "a" / "texts", error)) << error;

    EXPECT_EQ(ToText(dir.Read("a/texts/index.json")), R"([{"tag": "en_us"}])");
    EXPECT_EQ(ToText(dir.Read("a/texts/en_us.json")), R"({"messages": {}})");
    EXPECT_EQ(ToText(dir.Read("a/texts/shared.dat")), "\x01\x02");
}

TEST(RpkExtract, OnePieceBecomesTheFile) {
    const TempDir dir;
    std::string error;

    ASSERT_TRUE(Rpk::ExtractContent(MakeOnePiece("content"), dir.Path() / "file", error)) << error;
    EXPECT_EQ(ToText(dir.Read("file")), "content");
}

TEST(RpkExtract, OnePartBecomesTheFile) {
    const TempDir dir;
    std::string error;

    ASSERT_TRUE(Rpk::ExtractPart(MakeParts({{"index", "[]"}, {"en_us", "{}"}}), "en_us", dir.Path() / "file", error))
        << error;
    EXPECT_EQ(ToText(dir.Read("file")), "{}");
}

TEST(RpkExtract, SaysWhichPartsThereAre) {
    const TempDir dir;
    const Rpk::ResEntry resource = MakeParts({{"index", "[]"}, {"en_us", "{}"}});
    std::string error;

    EXPECT_FALSE(Rpk::ExtractPart(resource, "en_gb", dir.Path() / "file", error));
    EXPECT_EQ(error, "'PARTS' has no part 'en_gb', only index, en_us");

    EXPECT_FALSE(Rpk::ExtractPart(MakeOnePiece("content"), "en_us", dir.Path() / "file", error));
    EXPECT_EQ(error, "'PIECE' has no parts");
}

TEST(RpkExtract, RefusesWhatItCannotUnpack) {
    const TempDir dir;
    Rpk::ResEntry resource = MakeParts({{"index", "[]"}, {"en_us", "{}"}});
    std::string error;

    resource.data.back() ^= 0x01;

    EXPECT_FALSE(Rpk::ExtractContent(resource, dir.Path() / "texts", error));
    EXPECT_EQ(error, "part 'en_us' of 'PARTS' is damaged");

    EXPECT_FALSE(Rpk::ExtractPart(resource, "en_us", dir.Path() / "file", error));
    EXPECT_EQ(error, "part 'en_us' of 'PARTS' is damaged");

    EXPECT_FALSE(Rpk::ExtractContent({"IMAGE", ToBytes("a picture that nobody encoded")}, dir.Path() / "file", error));
    EXPECT_EQ(error, "'IMAGE' is damaged or not encoded");

    EXPECT_FALSE(Rpk::ExtractContent({"EMPTY", {}}, dir.Path() / "file", error));
    EXPECT_FALSE(std::filesystem::exists(dir.Path() / "file"));
}

TEST(RpkExtract, NoPartLeavesTheFolder) {
    const TempDir dir;
    std::string error;

    for (const char* const name : {"../out", "..\\out", "c:out", ".."}) {
        EXPECT_FALSE(Rpk::ExtractContent(MakeParts({{name, "[]"}}), dir.Path() / "texts", error)) << name;
        EXPECT_EQ(error, "part '" + std::string(name) + "' of 'PARTS' has no name for a file");
    }

    EXPECT_FALSE(std::filesystem::exists(dir.Path() / "out.json"));
}

TEST(RpkExtract, AFileIsNoFolder) {
    const TempDir dir;
    std::string error;

    dir.Write("file", "text");

    EXPECT_FALSE(Rpk::ExtractContent(MakeParts({{"index", "[]"}}), dir.Path() / "file", error));
    EXPECT_EQ(ToText(dir.Read("file")), "text");
}

TEST(RpkExtract, ListsTheParts) {
    const Rpk::ResEntry resource = MakeParts({{"index", "[]"}, {"en_us", "{}"}});
    const std::string text = Rpk::DescribeResource(resource);

    EXPECT_EQ(text.substr(0, text.find('\n')), "PARTS     " + std::to_string(resource.data.size()));
    EXPECT_NE(text.find("\n  index             "), std::string::npos) << text;
    EXPECT_NE(text.find("\n  en_us             "), std::string::npos) << text;

    EXPECT_EQ(Rpk::DescribeResource({"IMAGE", ToBytes("a picture that nobody encoded")}), "IMAGE     29\n");
}
