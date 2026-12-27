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

#include "rpk_test_files.hpp"

#include <gtest/gtest.h>

#include <random>

#include "rpk_res.hpp"

TempDir::TempDir() {
    std::random_device device;

    path = std::filesystem::temp_directory_path() / ("rpk_test_" + std::to_string(device()));
    std::filesystem::create_directories(path);
}

TempDir::~TempDir() {
    std::error_code code;

    std::filesystem::remove_all(path, code);
}

const std::filesystem::path& TempDir::Path() const { return path; }

void TempDir::Write(const std::string& name, const std::string& text) const {
    std::string error;
    const std::filesystem::path file = path / name;

    std::filesystem::create_directories(file.parent_path());
    ASSERT_TRUE(Rpk::WriteFile(file, std::vector<uint8_t>(text.begin(), text.end()), error)) << error;
}

std::vector<uint8_t> TempDir::Read(const std::string& name) const {
    std::vector<uint8_t> data;
    std::string error;

    EXPECT_TRUE(Rpk::ReadFile(path / name, data, error)) << error;

    return data;
}

std::string ToText(const std::vector<uint8_t>& data) { return std::string(data.begin(), data.end()); }

struct TestFile {
    const char* name;
    const char* text;
};

static constexpr TestFile Assets[] = {
    {"language/language.json",
     R"({"$schema": "../schemas/language.schema.json", "arguments": {"1a2b": {}, "3c4d": {}}, "retired": ["5e6f"]})"},
    {"language/en_us.language.json",
     R"({"$schema": "../schemas/language_text.schema.json", "author": "A", "tag": "en_us", "name": "English",
         "complete": true, "messages": {"1a2b": "One", "3c4d": "Two"}})"},
    {"language/hu_hu.language.json",
     R"({"$schema": "../schemas/language_text.schema.json", "tag": "hu_hu", "name": "Magyar", "fallback": "en_us",
         "complete": false, "messages": {"1a2b": "Egy"}})"},
    {"units/tank/tank.unit.json",
     R"({"$schema": "../../schemas/unit.schema.json", "author": "A", "id": "TANK", "speed": 4})"},
    {"units/tank/en_us.tank.unit.json",
     R"({"$schema": "../../schemas/unit_text.schema.json", "author": "A", "tag": "en_us", "id": "TANK",
         "gender": "neuter"})"},
    {"missions/custom.mission.json",
     R"({"$schema": "../schemas/mission.schema.json", "id": "custom", "intro": {}, "winloss_conditions": "SC_L0001"})"},
    {"missions/en_us.custom.mission.json",
     R"({"$schema": "../schemas/mission_text.schema.json", "tag": "en_us", "id": "custom", "title": "Custom",
         "intro": "Welcome"})"},
    {"subtitles/intro/intro.subtitle.json",
     R"({"$schema": "../../schemas/subtitle.schema.json", "id": "intro", "tracks": {"en": [{}, {}]}})"},
    {"subtitles/intro/en_us.intro.subtitle.json",
     R"({"$schema": "../../schemas/subtitle_text.schema.json", "tag": "en_us", "id": "intro",
         "captions": ["One", "Two"]})"},
    {"subtitles/intro/hu_hu.intro.subtitle.json",
     "{\"$schema\": \"../../schemas/subtitle_text.schema.json\", \"tag\": \"hu_hu\", \"id\": \"intro\", "
     "\"captions\": [\"Egy\", \"Kett\xc5\x91\"]}"},
};

void WriteAssets(const TempDir& dir) {
    for (const char* const type : {"language", "unit", "mission", "subtitle"}) {
        for (const char* const suffix : {"", "_text"}) {
            dir.Write(std::string("assets/schemas/") + type + suffix + ".schema.json",
                      R"({"$schema": "http://json-schema.org/draft-07/schema#", "type": "object"})");
        }
    }

    for (const TestFile& file : Assets) {
        dir.Write(std::string("assets/") + file.name, file.text);
    }
}
