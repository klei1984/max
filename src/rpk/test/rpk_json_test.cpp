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

#include "rpk_json.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <string>

#include "rpk_test_files.hpp"

static constexpr char SampleSchema[] = R"({
    "$schema": "http://json-schema.org/draft-07/schema#",
    "type": "object",
    "required": ["speed"],
    "properties": { "speed": { "type": "integer" } }
})";

static std::string ReadError(const TempDir& dir, const std::string& name) {
    Rpk::JsonReader reader;
    std::string error;

    EXPECT_EQ(reader.Read(dir.Path() / name, error), nullptr) << name;

    return error;
}

TEST(RpkJson, ParsesFileNames) {
    Rpk::JsonName name;
    std::string error;

    ASSERT_TRUE(Rpk::ParseJsonName("scripts/help.json", name, error)) << error;
    EXPECT_EQ(name.tag + "|" + name.name + "|" + name.type, "||help");

    ASSERT_TRUE(Rpk::ParseJsonName("es_419.help.json", name, error)) << error;
    EXPECT_EQ(name.tag + "|" + name.name + "|" + name.type, "es_419||help");

    ASSERT_TRUE(Rpk::ParseJsonName("commtwr.unit.json", name, error)) << error;
    EXPECT_EQ(name.tag + "|" + name.name + "|" + name.type, "|commtwr|unit");

    ASSERT_TRUE(Rpk::ParseJsonName("units/commtwr/sr_latn_rs.commtwr.unit.json", name, error)) << error;
    EXPECT_EQ(name.tag + "|" + name.name + "|" + name.type, "sr_latn_rs|commtwr|unit");

    EXPECT_FALSE(Rpk::ParseJsonName("hu-HU.commtwr.unit.json", name, error));
    EXPECT_NE(error.find("'hu-HU'"), std::string::npos) << error;
    EXPECT_FALSE(Rpk::ParseJsonName("a.b.c.unit.json", name, error));
    EXPECT_FALSE(Rpk::ParseJsonName("commtwr..json", name, error));
    EXPECT_FALSE(Rpk::ParseJsonName("commtwr.unit.lua", name, error));
}

TEST(RpkJson, ChecksFilesAgainstTheirSchemas) {
    TempDir dir;
    Rpk::JsonReader reader;
    std::string error;

    dir.Write("schemas/unit.schema.json", SampleSchema);
    dir.Write("tank.unit.json", R"({ "$schema": "schemas/unit.schema.json", "speed": 4 })");
    dir.Write("scout.unit.json", R"({ "$schema": "schemas/unit.schema.json", "speed": "fast" })");
    dir.Write("jeep.unit.json", R"({ "$schema": "schemas/unit.schema.json" })");

    const Rpk::Json* const tank = reader.Read(dir.Path() / "tank.unit.json", error);

    ASSERT_NE(tank, nullptr) << error;
    EXPECT_EQ(tank->at("speed").get<int>(), 4);
    EXPECT_EQ(reader.Read(dir.Path() / "schemas" / ".." / "tank.unit.json", error), tank);
    EXPECT_EQ(reader.GetPaths().size(), 2u);

    EXPECT_NE(ReadError(dir, "scout.unit.json").find("scout.unit.json: /speed: "), std::string::npos);
    EXPECT_NE(ReadError(dir, "jeep.unit.json").find("'speed'"), std::string::npos);
}

TEST(RpkJson, FilesNameTheSchemaOfTheirType) {
    TempDir dir;

    dir.Write("unit.schema.json", SampleSchema);
    dir.Write("tank.unit.json", R"({ "speed": 4 })");
    dir.Write("scout.unit.json", R"({ "$schema": "clan.schema.json", "speed": 4 })");
    dir.Write("en_us.tank.unit.json", R"({ "$schema": "unit.schema.json", "speed": 4 })");
    dir.Write("scale.mission.json", R"({ "$schema": "mission.schema.json" })");
    dir.Write("clan.schema.json", R"({ "$schema": "http://json-schema.org/draft-07/schema#", "type": "clan" })");
    dir.Write("musashi.clan.json", R"({ "$schema": "clan.schema.json" })");
    dir.Write("help.schema.json", R"({ "type": "object" })");
    dir.Write("help.json", R"({ "$schema": "help.schema.json" })");

    EXPECT_NE(ReadError(dir, "tank.unit.json").find("unit.schema.json"), std::string::npos);
    EXPECT_NE(ReadError(dir, "scout.unit.json").find("unit.schema.json"), std::string::npos);
    EXPECT_NE(ReadError(dir, "en_us.tank.unit.json").find("unit_text.schema.json"), std::string::npos);
    EXPECT_NE(ReadError(dir, "scale.mission.json").find("cannot open"), std::string::npos);
    EXPECT_NE(ReadError(dir, "musashi.clan.json").find("clan.schema.json: /type: "), std::string::npos);
    EXPECT_NE(ReadError(dir, "help.json").find("draft-07"), std::string::npos);
}

TEST(RpkJson, RefusesKeysDefinedTwice) {
    TempDir dir;
    Rpk::JsonReader reader;
    std::string error;

    dir.Write("unit.schema.json", SampleSchema);
    dir.Write("tank.unit.json", R"({ "$schema": "unit.schema.json", "speed": 4, "list": [{"a": 1}, {"a": 2}],
                                     "inner": { "speed": 1 } })");
    dir.Write("scout.unit.json", R"({ "$schema": "unit.schema.json", "speed": 4, "inner": { "a": 1 }, "speed": 5 })");
    dir.Write("jeep.unit.json", "{");

    EXPECT_NE(reader.Read(dir.Path() / "tank.unit.json", error), nullptr) << error;
    EXPECT_NE(ReadError(dir, "scout.unit.json").find("'speed' is defined twice"), std::string::npos);
    EXPECT_NE(ReadError(dir, "jeep.unit.json").find("jeep.unit.json: "), std::string::npos);
}

TEST(RpkJson, BringsStringsToNormalFormC) {
    TempDir dir;
    Rpk::JsonReader reader;
    std::string error;

    dir.Write("unit.schema.json", SampleSchema);
    dir.Write("tank.unit.json",
              "{ \"$schema\": \"unit.schema.json\", \"speed\": 4, \"names\": [{\"a\": \"e\xcc\x81\"}, \"\xc3\xa9\"] }");

    const Rpk::Json* const tank = reader.Read(dir.Path() / "tank.unit.json", error);

    ASSERT_NE(tank, nullptr) << error;
    EXPECT_EQ(tank->at("names").dump(), "[{\"a\":\"\xc3\xa9\"},\"\xc3\xa9\"]");
}
