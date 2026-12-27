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

#include <algorithm>
#include <string>
#include <vector>

#include "rpk_test_files.hpp"
#include "rpk_unpack.hpp"

static constexpr char PackMeta[] = R"({
    "original": [{ "id": 0, "names": ["COMMTWR", "ILOGO"] }],
    "patches": [
        { "name": "ILOGO", "file": "ILOGO" },
        { "name": "FONT_1", "file": "FONT1.ttf", "generated": true },
        { "name": "SC_L0001", "lua": "scripts/rules.lua" },
        { "name": "SC_CUST1", "json": "missions/custom.mission.json" },
        { "name": "INTROSUB", "json": "subtitles/intro/intro.subtitle.json" },
        { "name": "SC_UNITS", "objects": "units" },
        { "name": "SC_TEXT", "texts": ["language", "units", "missions", "subtitles"] }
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

static std::string Unpacked(const Rpk::ResEntry& entry) {
    return ToText(Rpk::UnpackEncoded(entry.data.data(), entry.data.size()));
}

/* Text that compresses well and spans several frame blocks. */
static std::string PackedContent() {
    std::string text;

    for (int i = 0; text.size() < 200000; ++i) {
        text += "line " + std::to_string(i % 977) + " of the packed resource\n";
    }

    return text;
}

class RpkPackFiles : public ::testing::Test {
protected:
    void SetUp() override {
        std::string error;

        WriteAssets(dir);
        dir.Write("assets/ILOGO", std::string("\x00\x01\x02", 3));
        dir.Write("assets/scripts/rules.lua", "return 1\n");
        dir.Write("generated/FONT1.ttf", "font");
        dir.Write("assets/resources.json", PackMeta);

        ASSERT_TRUE(Rpk::LoadMeta(dir.Path() / "assets" / "resources.json", meta, error)) << error;
    }

    /* The error of building the patches, empty on success. */
    std::string Build() {
        std::string error;

        return Rpk::BuildPatches(meta, dir.Path() / "generated", result, error) ? "" : error;
    }

    bool DependsOn(const std::string& name) const {
        const auto& paths = result.dependencies;

        return std::count(paths.begin(), paths.end(), (dir.Path() / name).lexically_normal()) == 1;
    }

    TempDir dir;
    Rpk::Meta meta;
    Rpk::PackResult result;
};

TEST_F(RpkPackFiles, PacksEveryKind) {
    ASSERT_EQ(Build(), "");
    ASSERT_EQ(result.entries.size(), 7u);
    EXPECT_EQ(FindEntry(result, "COMMTWR"), nullptr);

    EXPECT_EQ(ToText(FindEntry(result, "ILOGO")->data), std::string("\x00\x01\x02", 3));
    EXPECT_EQ(ToText(FindEntry(result, "FONT_1")->data), "font");
    EXPECT_EQ(Unpacked(*FindEntry(result, "SC_L0001")).rfind("\x1bLua", 0), 0u);
    EXPECT_EQ(
        Unpacked(*FindEntry(result, "SC_CUST1")),
        R"({"$schema":"../schemas/mission.schema.json","id":"custom","intro":{},"winloss_conditions":"SC_L0001"})");
    EXPECT_EQ(Unpacked(*FindEntry(result, "SC_UNITS")), R"({"TANK":{"speed":4}})");
}

TEST_F(RpkPackFiles, PacksTheTextsByLanguage) {
    ASSERT_EQ(Build(), "");

    const std::vector<uint8_t>& texts = FindEntry(result, "SC_TEXT")->data;

    EXPECT_EQ(Rpk::ReadPartTable(texts).size(), 3u);
    EXPECT_EQ(ToText(Rpk::UnpackPart(texts, "index")),
              R"([{"tag":"en_us","name":"English","complete":true},)"
              R"({"tag":"hu_hu","name":"Magyar","fallback":"en_us","complete":false}])");
    EXPECT_EQ(ToText(Rpk::UnpackPart(texts, "en_us")),
              R"({"language":{"messages":{"1a2b":"One","3c4d":"Two"}},)"
              R"("mission":{"custom":{"title":"Custom","intro":"Welcome"}},)"
              R"("subtitle":{"intro":{"captions":["One","Two"]}},"unit":{"TANK":{"gender":"neuter"}}})");
    EXPECT_EQ(result.missing_texts.size(), 3u);
}

TEST_F(RpkPackFiles, ListsEveryInput) {
    ASSERT_EQ(Build(), "");

    for (const char* const name :
         {"assets/ILOGO", "generated/FONT1.ttf", "assets/scripts/rules.lua", "assets/missions/custom.mission.json",
          "assets/missions/en_us.custom.mission.json", "assets/schemas/mission_text.schema.json", "assets/units",
          "assets/units/tank", "assets/missions"}) {
        EXPECT_TRUE(DependsOn(name)) << name;
    }
}

TEST_F(RpkPackFiles, ReportsMissingFiles) {
    std::string error;

    EXPECT_FALSE(Rpk::BuildPatches(meta, dir.Path() / "elsewhere", result, error));
    EXPECT_EQ(error.rfind("FONT_1: ", 0), 0u) << error;
}

TEST_F(RpkPackFiles, ReportsLuaErrors) {
    dir.Write("assets/scripts/rules.lua", "return = 1\n");

    EXPECT_NE(Build().find("rules.lua:1:"), std::string::npos);
}

TEST_F(RpkPackFiles, ReportsObjectsThatNoPatchPacks) {
    dir.Write("assets/missions/demo.mission.json",
              R"({"$schema": "../schemas/mission.schema.json", "id": "demo", "winloss_conditions": "SC_L0001"})");
    dir.Write("assets/missions/en_us.demo.mission.json",
              R"({"$schema": "../schemas/mission_text.schema.json", "tag": "en_us", "id": "demo", "title": "Demo"})");

    EXPECT_NE(Build().find("demo.mission.json: no patch packs the file"), std::string::npos);
}

TEST_F(RpkPackFiles, ScriptFieldsNameLuaPatches) {
    std::string error;

    EXPECT_TRUE(
        Rpk::CheckScriptFields(Rpk::Json::parse(R"({"list": [{"winloss_conditions": "SC_L0001"}]})"), meta, error))
        << error;
    EXPECT_TRUE(Rpk::CheckScriptFields(Rpk::Json::parse(R"({"winloss_conditions": {"nested": 1}})"), meta, error))
        << error;

    EXPECT_FALSE(
        Rpk::CheckScriptFields(Rpk::Json::parse(R"({"list": [{"winloss_conditions": "SC_CUST1"}]})"), meta, error));
    EXPECT_NE(error.find("SC_CUST1"), std::string::npos);

    dir.Write("assets/missions/custom.mission.json",
              R"({"$schema": "../schemas/mission.schema.json", "id": "custom", "intro": {},
                  "winloss_conditions": "return true"})");
    EXPECT_NE(Build().find("custom.mission.json: 'winloss_conditions'"), std::string::npos);
}

TEST(RpkPack, DamagedFramesFail) {
    const std::string text = PackedContent();
    const std::vector<uint8_t> content(text.begin(), text.end());
    std::vector<uint8_t> output(content.size());
    std::vector<uint8_t> frame;
    std::string error;

    ASSERT_TRUE(Rpk::PackFrame(content, frame, error)) << error;
    ASSERT_EQ(Rpk::GetFrameContentSize(frame.data(), frame.size()), content.size());
    ASSERT_TRUE(Rpk::UnpackFrame(frame.data(), frame.size(), output.data(), output.size()));
    EXPECT_EQ(output, content);

    std::vector<uint8_t> damaged = frame;

    damaged[0] ^= 0x01;
    EXPECT_EQ(Rpk::GetFrameContentSize(damaged.data(), damaged.size()), 0u);

    damaged = frame;
    damaged[damaged.size() / 2] ^= 0x01;
    EXPECT_FALSE(Rpk::UnpackFrame(damaged.data(), damaged.size(), output.data(), output.size()));

    damaged = frame;
    damaged.back() ^= 0x01;
    EXPECT_FALSE(Rpk::UnpackFrame(damaged.data(), damaged.size(), output.data(), output.size()));

    damaged = frame;
    damaged.push_back(0);
    EXPECT_FALSE(Rpk::UnpackFrame(damaged.data(), damaged.size(), output.data(), output.size()));

    EXPECT_FALSE(Rpk::UnpackFrame(frame.data(), frame.size() - 1, output.data(), output.size()));
    EXPECT_FALSE(Rpk::UnpackFrame(frame.data(), frame.size(), output.data(), output.size() - 1));
}

TEST(RpkPack, EmptyFilesHaveNoPackedForm) {
    std::vector<uint8_t> frame;
    std::string error;

    EXPECT_FALSE(Rpk::PackFrame({}, frame, error));
    EXPECT_FALSE(error.empty());
}

TEST(RpkPack, DepfileEscapesSpecialCharacters) {
    const std::string text = Rpk::FormatDepfile("out dir/PATCHES.RES", {"a b/x.json", "c#d/$y.lua"});

    EXPECT_EQ(text, "out\\ dir/PATCHES.RES: \\\n  a\\ b/x.json \\\n  c\\#d/$$y.lua\n");
}
