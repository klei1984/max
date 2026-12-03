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

#include "rpk_pack.hpp"

#include <gtest/gtest.h>

#include <string>
#include <vector>

#include "rpk_encoding.hpp"
#include "rpk_test_files.hpp"

static constexpr char PackMeta[] = R"({
    "original": [{ "id": 0, "names": ["COMMTWR", "ILOGO"] }],
    "patches": [
        { "name": "ILOGO", "file": "ILOGO" },
        { "name": "FONT_1", "file": "FONT1.ttf", "generated": true },
        { "name": "SC_L0001", "lua": "scripts/rules.lua" },
        { "name": "SC_CUST1", "json": "scripts/custom.json" },
        { "name": "INTROSUB", "text": "maxint.json" }
    ],
    "script_fields": ["winloss_conditions"]
})";

static const Rpk::ResEntry* FindEntry(const Rpk::PackResult& result, const std::string& name) {
    for (const auto& entry : result.entries) {
        if (entry.name == name) {
            return &entry;
        }
    }

    return nullptr;
}

static std::string Decoded(const Rpk::ResEntry& entry) {
    std::vector<uint8_t> data = entry.data;

    Rpk::Decode(data.data(), data.size());

    return ToText(data);
}

class RpkPackFiles : public ::testing::Test {
protected:
    void SetUp() override {
        std::string error;

        dir.Write("assets/ILOGO", std::string("\x00\x01\x02", 3));
        dir.Write("assets/scripts/rules.lua", "return 1\n");
        dir.Write("assets/scripts/custom.json",
                  "{\n  \"b\": 1,\n  \"a\": [1, 2],\n  \"winloss_conditions\": \"SC_L0001\"\n}\n");
        dir.Write("generated/FONT1.ttf", "font");
        dir.Write("assets/resources.json", PackMeta);

        ASSERT_TRUE(Rpk::LoadMeta(dir.Path() / "assets" / "resources.json", meta, error)) << error;
    }

    TempDir dir;
    Rpk::Meta meta;
};

TEST_F(RpkPackFiles, PacksEveryKind) {
    Rpk::PackResult result;
    std::string error;

    ASSERT_TRUE(Rpk::BuildPatches(meta, dir.Path() / "generated", result, error)) << error;
    ASSERT_EQ(result.entries.size(), 5u);
    EXPECT_EQ(FindEntry(result, "COMMTWR"), nullptr);

    EXPECT_EQ(ToText(FindEntry(result, "ILOGO")->data), std::string("\x00\x01\x02", 3));
    EXPECT_EQ(ToText(FindEntry(result, "FONT_1")->data), "font");
    EXPECT_EQ(ToText(FindEntry(result, "INTROSUB")->data), std::string("maxint.json\0", 12));
    EXPECT_EQ(Decoded(*FindEntry(result, "SC_CUST1")), R"({"b":1,"a":[1,2],"winloss_conditions":"SC_L0001"})");
    EXPECT_EQ(Decoded(*FindEntry(result, "SC_L0001")).rfind("\x1bLua", 0), 0u);
}

TEST_F(RpkPackFiles, ListsEveryInputFile) {
    Rpk::PackResult result;
    std::string error;

    ASSERT_TRUE(Rpk::BuildPatches(meta, dir.Path() / "generated", result, error)) << error;
    ASSERT_EQ(result.dependencies.size(), 4u);
    EXPECT_EQ(result.dependencies[0], (dir.Path() / "assets" / "ILOGO").lexically_normal());
    EXPECT_EQ(result.dependencies[1], (dir.Path() / "generated" / "FONT1.ttf").lexically_normal());
}

TEST_F(RpkPackFiles, ReportsMissingFiles) {
    Rpk::PackResult result;
    std::string error;

    EXPECT_FALSE(Rpk::BuildPatches(meta, dir.Path() / "elsewhere", result, error));
    EXPECT_EQ(error.rfind("FONT_1: ", 0), 0u) << error;
}

TEST_F(RpkPackFiles, ReportsLuaErrors) {
    Rpk::PackResult result;
    std::string error;

    dir.Write("assets/scripts/rules.lua", "return = 1\n");

    EXPECT_FALSE(Rpk::BuildPatches(meta, dir.Path() / "generated", result, error));
    EXPECT_NE(error.find("rules.lua:1:"), std::string::npos) << error;
}

TEST_F(RpkPackFiles, MinifyChecksScriptFields) {
    std::string output;
    std::string error;

    EXPECT_TRUE(Rpk::MinifyJson(R"({"list": [{"winloss_conditions": "SC_L0001"}]})", meta, output, error)) << error;
    EXPECT_EQ(output, R"({"list":[{"winloss_conditions":"SC_L0001"}]})");

    EXPECT_FALSE(Rpk::MinifyJson(R"({"list": [{"winloss_conditions": "SC_CUST1"}]})", meta, output, error));
    EXPECT_NE(error.find("SC_CUST1"), std::string::npos);

    EXPECT_FALSE(Rpk::MinifyJson(R"({"winloss_conditions": "return true"})", meta, output, error));
    EXPECT_FALSE(Rpk::MinifyJson("{", meta, output, error));

    EXPECT_TRUE(Rpk::MinifyJson(R"({"winloss_conditions": {"nested": 1}})", meta, output, error)) << error;
}

TEST(RpkPack, MinifyKeepsUnicodeAndNumbers) {
    Rpk::Meta meta;
    std::string output;
    std::string error;

    ASSERT_TRUE(
        Rpk::MinifyJson("{ \"text\": \"\xc3\xa9\\u00e9\", \"real\": 0.5, \"big\": 12345678901 }", meta, output, error))
        << error;
    EXPECT_EQ(output, "{\"text\":\"\xc3\xa9\xc3\xa9\",\"real\":0.5,\"big\":12345678901}");
}

TEST(RpkPack, DepfileEscapesSpecialCharacters) {
    const std::string text = Rpk::FormatDepfile("out dir/PATCHES.RES", {"a b/x.json", "c#d/$y.lua"});

    EXPECT_EQ(text, "out\\ dir/PATCHES.RES: \\\n  a\\ b/x.json \\\n  c\\#d/$$y.lua\n");
}
