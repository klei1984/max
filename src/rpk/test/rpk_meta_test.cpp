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

#include "rpk_meta.hpp"

#include <gtest/gtest.h>

#include <string>

#include "rpk_test_files.hpp"

static constexpr char SampleMeta[] = R"({
    "original": [
        { "id": 0, "names": ["COMMTWR", "POWERSTN", "UNIT_END"] },
        { "id": 5, "names": ["ILOGO", "WORLD_S"] }
    ],
    "aliases": { "UNIT_START": "COMMTWR" },
    "patches": [
        { "name": "ILOGO", "file": "ILOGO" },
        { "name": "FONT_1", "file": "FONT1.ttf", "generated": true },
        { "name": "SC_L0001", "lua": "scripts/default.lua" },
        { "name": "SC_CUST1", "json": "missions/custom.json" },
        { "name": "SC_D0001", "json": "missions/demo.json" },
        { "name": "SC_UNITS", "objects": "units" },
        { "name": "SC_TEXT", "texts": ["units", "missions"] }
    ],
    "ranges": { "SC_MIS": ["SC_CUST1", "SC_D0001"] },
    "script_fields": ["winloss_conditions"]
})";

static bool Parse(const std::string& text, Rpk::Meta& meta, std::string& error) {
    return Rpk::ParseMeta(text, "base", meta, error);
}

static std::string ParseError(const std::string& text) {
    Rpk::Meta meta;
    std::string error;

    EXPECT_FALSE(Parse(text, meta, error));

    return error;
}

TEST(RpkMeta, NumbersOriginalsAndPatches) {
    Rpk::Meta meta;
    std::string error;

    ASSERT_TRUE(Parse(SampleMeta, meta, error)) << error;

    ASSERT_EQ(meta.resources.size(), 11u);
    EXPECT_EQ(meta.Find("COMMTWR")->id, 0u);
    EXPECT_EQ(meta.Find("UNIT_END")->id, 2u);
    EXPECT_EQ(meta.Find("ILOGO")->id, 5u);
    EXPECT_EQ(meta.Find("WORLD_S")->id, 6u);
    EXPECT_EQ(meta.Find("FONT_1")->id, 7u);
    EXPECT_EQ(meta.Find("SC_TEXT")->id, 12u);
    EXPECT_EQ(meta.resource_end, 13u);
    EXPECT_EQ(meta.base_dir, std::filesystem::path("base"));

    for (size_t i = 1; i < meta.resources.size(); ++i) {
        EXPECT_LT(meta.resources[i - 1].id, meta.resources[i].id);
    }
}

TEST(RpkMeta, PatchesKeepTheirKind) {
    Rpk::Meta meta;
    std::string error;

    ASSERT_TRUE(Parse(SampleMeta, meta, error)) << error;

    EXPECT_EQ(meta.Find("COMMTWR")->kind, Rpk::ContentKind::Original);

    const Rpk::Resource* const ilogo = meta.Find("ILOGO");

    EXPECT_EQ(ilogo->kind, Rpk::ContentKind::File);
    EXPECT_EQ(ilogo->sources, std::vector<std::string>{"ILOGO"});
    EXPECT_FALSE(ilogo->generated);

    EXPECT_TRUE(meta.Find("FONT_1")->generated);
    EXPECT_EQ(meta.Find("SC_L0001")->kind, Rpk::ContentKind::Lua);
    EXPECT_EQ(meta.Find("SC_CUST1")->kind, Rpk::ContentKind::Json);
    EXPECT_EQ(meta.Find("SC_UNITS")->kind, Rpk::ContentKind::Objects);
    EXPECT_EQ(meta.Find("SC_UNITS")->sources, std::vector<std::string>{"units"});
    EXPECT_EQ(meta.Find("SC_TEXT")->kind, Rpk::ContentKind::Texts);
    EXPECT_EQ(meta.Find("SC_TEXT")->sources, (std::vector<std::string>{"units", "missions"}));
    EXPECT_EQ(meta.Find("MISSING"), nullptr);
}

TEST(RpkMeta, ReadsAliasesRangesAndScriptFields) {
    Rpk::Meta meta;
    std::string error;

    ASSERT_TRUE(Parse(SampleMeta, meta, error)) << error;

    ASSERT_EQ(meta.aliases.size(), 1u);
    EXPECT_EQ(meta.aliases[0].name, "UNIT_START");
    EXPECT_EQ(meta.aliases[0].target, "COMMTWR");

    ASSERT_EQ(meta.ranges.size(), 1u);
    EXPECT_EQ(meta.ranges[0].name, "SC_MIS");
    EXPECT_EQ(meta.ranges[0].first, "SC_CUST1");
    EXPECT_EQ(meta.ranges[0].last, "SC_D0001");

    ASSERT_EQ(meta.script_fields.size(), 1u);
    EXPECT_EQ(meta.script_fields[0], "winloss_conditions");
}

TEST(RpkMeta, ValidatesNames) {
    EXPECT_TRUE(Rpk::IsValidName("SC_L0001"));
    EXPECT_TRUE(Rpk::IsValidName("A"));
    EXPECT_FALSE(Rpk::IsValidName(""));
    EXPECT_FALSE(Rpk::IsValidName("TOO_LONG9"));
    EXPECT_FALSE(Rpk::IsValidName("lower"));
    EXPECT_FALSE(Rpk::IsValidName("A-B"));
    EXPECT_FALSE(Rpk::IsValidName("1ABC"));

    EXPECT_TRUE(Rpk::IsValidSymbol("UNIT_START"));
    EXPECT_FALSE(Rpk::IsValidSymbol(""));
    EXPECT_FALSE(Rpk::IsValidSymbol("9LIVES"));
    EXPECT_FALSE(Rpk::IsValidSymbol("Mixed"));

    EXPECT_NE(ParseError(R"({"original": [{"id": 0, "names": ["bad"]}]})").find("bad"), std::string::npos);
    EXPECT_NE(ParseError(R"({"original": [{"id": 0, "names": ["LONGNAME9"]}]})").find("LONGNAME9"), std::string::npos);
    EXPECT_NE(ParseError(R"({"original": [{"id": 0, "names": ["A"]}], "aliases": {"RESOURCE_E": "A"}})").find("twice"),
              std::string::npos);
}

TEST(RpkMeta, RejectsDuplicates) {
    EXPECT_NE(ParseError(R"({"original": [{"id": 0, "names": ["A", "A"]}]})").find("twice"), std::string::npos);
    EXPECT_NE(ParseError(R"({"original": [{"id": 0, "names": ["A"]}, {"id": 0, "names": ["B"]}]})").find("share"),
              std::string::npos);
    EXPECT_NE(ParseError(R"({"original": [{"id": 0, "names": ["A"]}],
                             "patches": [{"name": "A", "file": "a"}, {"name": "A", "file": "b"}]})")
                  .find("twice"),
              std::string::npos);
    EXPECT_NE(ParseError(R"({"original": [{"id": 0, "names": ["A"]}], "aliases": {"A": "A"}})").find("twice"),
              std::string::npos);
    EXPECT_NE(
        ParseError(R"({"original": [{"id": 0, "names": ["R_S"]}], "ranges": {"R": ["R_S", "R_S"]}})").find("twice"),
        std::string::npos);
}

TEST(RpkMeta, RejectsMalformedPatches) {
    EXPECT_FALSE(ParseError(R"({"patches": [{"name": "A"}]})").empty());
    EXPECT_FALSE(ParseError(R"({"patches": [{"name": "A", "file": "a", "lua": "a.lua"}]})").empty());
    EXPECT_FALSE(ParseError(R"({"patches": [{"name": "A", "lua": "a.lua", "generated": true}]})").empty());
    EXPECT_FALSE(ParseError(R"({"patches": [{"name": "A", "objects": "a", "generated": true}]})").empty());
    EXPECT_FALSE(ParseError(R"({"patches": [{"name": "A", "objects": ["a"]}]})").empty());
    EXPECT_FALSE(ParseError(R"({"patches": [{"name": "A", "texts": "a"}]})").empty());
    EXPECT_FALSE(ParseError(R"({"patches": [{"name": "A", "texts": []}]})").empty());
    EXPECT_FALSE(ParseError(R"({"patches": [{"name": "A", "texts": ["a", 5]}]})").empty());
    EXPECT_FALSE(ParseError(R"({"patches": [{"file": "a"}]})").empty());
    EXPECT_FALSE(ParseError(R"({"patches": [{"name": "A", "json": 5}]})").empty());
    EXPECT_FALSE(ParseError(R"({"patches": {}})").empty());
}

TEST(RpkMeta, RejectsBadAliasesAndRanges) {
    EXPECT_NE(ParseError(R"({"aliases": {"X": "NOWHERE"}})").find("NOWHERE"), std::string::npos);
    EXPECT_FALSE(ParseError(R"({"original": [{"id": 0, "names": ["A", "B"]}], "ranges": {"R": ["B", "A"]}})").empty());
    EXPECT_NE(ParseError(R"({"original": [{"id": 0, "names": ["A"]}, {"id": 5, "names": ["B"]}],
                             "ranges": {"R": ["A", "B"]}})")
                  .find("gap"),
              std::string::npos);
    EXPECT_FALSE(ParseError(R"({"original": [{"id": 0, "names": ["A"]}], "ranges": {"R": ["A"]}})").empty());
}

TEST(RpkMeta, RejectsUnknownKeys) {
    EXPECT_NE(ParseError(R"({"patch": []})").find("'patch'"), std::string::npos);
    EXPECT_NE(ParseError(R"({"original": [{"id": 0, "name": ["A"], "names": ["A"]}]})").find("'name'"),
              std::string::npos);
    EXPECT_NE(ParseError(R"({"patches": [{"name": "A", "file": "a", "generatd": true}]})").find("'generatd'"),
              std::string::npos);
}

TEST(RpkMeta, RejectsInvalidJson) {
    EXPECT_FALSE(ParseError("{").empty());
    EXPECT_FALSE(ParseError("[]").empty());
    EXPECT_FALSE(ParseError(R"({"original": [{"id": -1, "names": ["A"]}]})").empty());
    EXPECT_FALSE(ParseError(R"({"original": [{"id": 65535, "names": ["A"]}]})").empty());
}

TEST(RpkMeta, LoadUsesTheFileDirectory) {
    TempDir dir;
    Rpk::Meta meta;
    std::string error;

    dir.Write("assets/resources.json", SampleMeta);

    ASSERT_TRUE(Rpk::LoadMeta(dir.Path() / "assets" / "resources.json", meta, error)) << error;
    EXPECT_EQ(meta.base_dir, dir.Path() / "assets");

    EXPECT_FALSE(Rpk::LoadMeta(dir.Path() / "missing.json", meta, error));
}
