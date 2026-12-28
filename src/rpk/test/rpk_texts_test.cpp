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

#include "rpk_texts.hpp"

#include <gtest/gtest.h>

#include <string>
#include <vector>

#include "rpk_test_files.hpp"

static const std::vector<std::string> Folders = {"language", "units", "missions", "subtitles"};

class RpkTexts : public ::testing::Test {
protected:
    void SetUp() override { WriteAssets(dir); }

    /* The error of loading and checking the files, empty if they pass. */
    std::string Check() {
        std::vector<std::filesystem::path> scanned;
        Rpk::JsonReader reader;
        std::string error;

        objects.clear();

        if (Rpk::LoadTextObjects(dir.Path() / "assets", Folders, reader, objects, scanned, error) &&
            Rpk::CheckTexts(objects, missing, error)) {
            index = Rpk::BuildLanguageIndex(objects).dump();
            texts = Rpk::MergeTexts(objects, "hu_hu").dump();
            error.clear();
        }

        return error;
    }

    void ExpectError(const std::string& file, const std::string& text, const std::string& expected) {
        dir.Write("assets/" + file, text);

        const std::string error = Check();

        EXPECT_NE(error.find(expected), std::string::npos) << file << ": " << error;
    }

    TempDir dir;
    Rpk::TextObjects objects;
    std::vector<Rpk::MissingText> missing;
    std::string index;
    std::string texts;
};

TEST_F(RpkTexts, MergesTheTextsOfALanguage) {
    ASSERT_EQ(Check(), "");
    EXPECT_EQ(index, R"([{"tag":"en_us","name":"English","complete":true},)"
                     R"({"tag":"hu_hu","name":"Magyar","fallback":"en_us","complete":false}])");
    EXPECT_EQ(texts, R"({"language":{"messages":{"1a2b":"Egy"}},"subtitle":{"intro":{"captions":["Egy","Kett)"
                     "\xc5\x91"
                     R"("]}}})");
}

TEST_F(RpkTexts, ListsWhatALanguageLacks) {
    ASSERT_EQ(Check(), "");
    ASSERT_EQ(missing.size(), 3u);
    EXPECT_EQ(missing[0].tag + " " + missing[0].type + " " + missing[0].item, "hu_hu language 3c4d");
    EXPECT_EQ(missing[1].tag + " " + missing[1].type + " " + missing[1].item, "hu_hu mission custom");
    EXPECT_EQ(missing[2].tag + " " + missing[2].type + " " + missing[2].item, "hu_hu unit TANK");
    EXPECT_EQ(Rpk::SummarizeMissingTexts(missing),
              std::vector<std::string>{"hu_hu lacks 1 messages, 1 units, 1 missions"});
}

TEST_F(RpkTexts, VariantsOfALanguageShareTheirTexts) {
    dir.Write("assets/language/en_gb.language.json",
              R"({"$schema": "../schemas/language_text.schema.json", "tag": "en_gb", "name": "English UK",
                  "fallback": "en_us", "complete": true, "messages": {}})");

    ASSERT_EQ(Check(), "");
    EXPECT_EQ(missing.size(), 3u);
}

TEST_F(RpkTexts, ListsAStoryWithoutText) {
    dir.Write(
        "assets/missions/hu_hu.custom.mission.json",
        R"({"$schema": "../schemas/mission_text.schema.json", "tag": "hu_hu", "id": "custom", "title": "Egyedi"})");

    ASSERT_EQ(Check(), "");
    ASSERT_EQ(missing.size(), 3u);
    EXPECT_EQ(missing[1].item, "custom/intro");
}

TEST_F(RpkTexts, AnEmptyTextNeedsNoTranslation) {
    dir.Write("assets/missions/custom.mission.json",
              R"({"$schema": "../schemas/mission.schema.json", "id": "custom"})");
    dir.Write("assets/missions/en_us.custom.mission.json",
              R"({"$schema": "../schemas/mission_text.schema.json", "tag": "en_us", "id": "custom", "title": ""})");

    ASSERT_EQ(Check(), "");
    ASSERT_EQ(missing.size(), 2u);
    EXPECT_EQ(missing[1].item, "TANK");
}

TEST_F(RpkTexts, RefusesUnknownMessages) {
    ExpectError("language/hu_hu.language.json",
                R"({"$schema": "../schemas/language_text.schema.json", "tag": "hu_hu", "name": "Magyar",
                    "fallback": "en_us", "complete": false, "messages": {"7a7a": "Hat"}})",
                "hu_hu has a text for '7a7a'");
}

TEST_F(RpkTexts, TheBaseLanguageHasEveryText) {
    ExpectError("language/en_us.language.json",
                R"({"$schema": "../schemas/language_text.schema.json", "tag": "en_us", "name": "English",
                    "complete": true, "messages": {"1a2b": "One"}})",
                "en_us lacks the text of '3c4d'");
}

TEST_F(RpkTexts, EveryObjectHasABaseText) {
    ExpectError("units/scout/scout.unit.json", R"({"$schema": "../../schemas/unit.schema.json", "id": "SCOUT"})",
                "en_us lacks the text of 'SCOUT'");
}

TEST_F(RpkTexts, TextsStandBesideTheirData) {
    ExpectError("units/en_us.tank.unit.json",
                R"({"$schema": "../schemas/unit_text.schema.json", "tag": "en_us", "id": "TANK"})", "tank.unit.json");
}

TEST_F(RpkTexts, TextsNameTheirObject) {
    ExpectError("units/tank/hu_hu.tank.unit.json",
                R"({"$schema": "../../schemas/unit_text.schema.json", "tag": "hu_hu", "id": "SCOUT"})",
                "tank.unit.json");
}

TEST_F(RpkTexts, TagsEqualTheFileName) {
    ExpectError("units/tank/hu_hu.tank.unit.json",
                R"({"$schema": "../../schemas/unit_text.schema.json", "tag": "hu_HU", "id": "TANK"})", "'tag'");
}

TEST_F(RpkTexts, IdsAreUnique) {
    ExpectError("units/scout/scout.unit.json", R"({"$schema": "../../schemas/unit.schema.json", "id": "TANK"})",
                "has the same id");
}

TEST_F(RpkTexts, LanguagesHaveMessages) {
    ExpectError("units/tank/de_de.tank.unit.json",
                R"({"$schema": "../../schemas/unit_text.schema.json", "tag": "de_de", "id": "TANK"})",
                "de_de has no messages");
}

TEST_F(RpkTexts, RefusesUnknownLanguages) {
    ExpectError("language/xx_yy.language.json", R"({"$schema": "../schemas/language.schema.json"})",
                "'xx_yy' is no language");
}

TEST_F(RpkTexts, FallbacksEndInTheBaseLanguage) {
    ExpectError("language/hu_hu.language.json",
                R"({"$schema": "../schemas/language_text.schema.json", "tag": "hu_hu", "name": "Magyar",
                    "fallback": "hu_hu", "complete": false, "messages": {}})",
                "the fallbacks of hu_hu");
}

TEST_F(RpkTexts, RetiredKeysNeverReturn) {
    ExpectError("language/language.json",
                R"({"$schema": "../schemas/language.schema.json", "arguments": {"1a2b": {}, "3c4d": {}},
                    "retired": ["3c4d"]})",
                "3c4d is retired");
}

TEST_F(RpkTexts, EveryVoiceHasTheSameCues) {
    ExpectError("subtitles/intro/intro.subtitle.json",
                R"({"$schema": "../../schemas/subtitle.schema.json", "id": "intro",
                    "tracks": {"en": [{}, {}], "hu": [{}, {}, {}]}})",
                "the voice hu has 3 cues, not 2");
}

TEST_F(RpkTexts, EveryCueHasACaption) {
    ExpectError("subtitles/intro/intro.subtitle.json",
                R"({"$schema": "../../schemas/subtitle.schema.json", "id": "intro",
                    "tracks": {"en": [{}, {}, {}]}})",
                "en_us has 2 captions, not 3");
}

TEST_F(RpkTexts, StoryTextsNeedABlock) {
    ExpectError("missions/custom.mission.json", R"({"$schema": "../schemas/mission.schema.json", "id": "custom"})",
                "'custom/intro', which the data lacks");
}

TEST_F(RpkTexts, PathsFitTheArchives) {
    ExpectError("units/Scout/scout.unit.json", R"({"$schema": "../../schemas/unit.schema.json", "id": "SCOUT"})",
                "use lowercase ASCII");
}

/* English has a unit with a form and a description, German has genders and forms of its own. */
class RpkNouns : public RpkTexts {
protected:
    void SetUp() override {
        RpkTexts::SetUp();

        dir.Write("assets/language/en_us.language.json",
                  R"({"$schema": "../schemas/language_text.schema.json", "tag": "en_us", "name": "English",
                      "complete": true, "grammar": {"genders": [], "forms": {"other": {"number": "plural"}}},
                      "nouns": {"gold": {"name": "Gold"}}, "messages": {"1a2b": "One", "3c4d": "Two"}})");
        WriteGerman(R"("nouns": {"gold": {"gender": "neuter", "name": "Gold"}}, )");
        WriteUnit("en_us", R"("name": "Tank", "forms": {"other": "Tanks"}, "description": "A tank")");
    }

    void WriteGerman(const std::string& nouns) {
        dir.Write("assets/language/de_de.language.json",
                  R"({"$schema": "../schemas/language_text.schema.json", "tag": "de_de", "name": "Deutsch",
                      "fallback": "en_us", "complete": false, "grammar": {"genders": ["masculine", "neuter"],
                      "forms": {"nom_pl": {"number": "plural"}, "gen": {"case": "genitive"}}}, )" +
                      nouns + R"("messages": {"1a2b": "Eins", "3c4d": "Zwei"}})");
    }

    void WriteUnit(const std::string& tag, const std::string& text) {
        dir.Write("assets/units/tank/" + tag + ".tank.unit.json",
                  R"({"$schema": "../../schemas/unit_text.schema.json", "tag": ")" + tag + R"(", "id": "TANK", )" +
                      text + "}");
    }

    /* What German lacks but for the missions and subtitles, or the error. */
    std::string ListGaps() {
        std::string result = Check();

        for (const auto& text : missing) {
            if (result.empty() || result.front() == '-') {
                if (text.tag == "de_de" && text.type != "mission" && text.type != "subtitle") {
                    result += "- " + text.type + " " + text.item + " ";
                }
            }
        }

        return result;
    }
};

TEST_F(RpkNouns, HaveTheGenderAndTheFormsOfTheirLanguage) {
    WriteUnit("de_de", R"("gender": "masculine", "name": "Panzer", "forms": {"nom_pl": "Panzer", "gen": "Panzers"},
                          "description": "Ein Panzer")");

    EXPECT_EQ(ListGaps(), "");
}

TEST_F(RpkNouns, ListsWhatANounLacks) {
    WriteUnit("de_de", R"("name": "Panzer", "forms": {"gen": "Panzers"})");

    EXPECT_EQ(ListGaps(), "- unit TANK/description - gender TANK - form TANK/nom_pl ");
    EXPECT_NE(Rpk::SummarizeMissingTexts(missing).front().find("1 units, 1 genders, 1 noun forms"), std::string::npos);
}

TEST_F(RpkNouns, ListsTheNounsOfALanguage) {
    WriteUnit("de_de", R"("gender": "masculine", "name": "Panzer", "forms": {"nom_pl": "Panzer", "gen": "Panzers"},
                          "description": "Ein Panzer")");
    WriteGerman("");

    EXPECT_EQ(ListGaps(), "- language nouns/gold ");

    WriteGerman(R"("nouns": {"gold": {"name": "Gold"}}, )");

    EXPECT_EQ(ListGaps(), "- gender gold ");
}

TEST_F(RpkNouns, NeedFormsOnlyWhereTheBaseLanguageHasThem) {
    WriteUnit("en_us", R"("name": "Tank")");
    WriteUnit("de_de", R"("gender": "masculine", "name": "Panzer")");

    EXPECT_EQ(ListGaps(), "");
}

TEST_F(RpkNouns, HaveNothingThatTheirLanguageLacks) {
    WriteUnit("de_de", R"("gender": "feminine", "name": "Panzer")");

    EXPECT_EQ(ListGaps(), "the gender feminine of 'TANK' is none of de_de");

    WriteUnit("de_de", R"("gender": "masculine", "name": "Panzer", "forms": {"dat": "Panzer"})");

    EXPECT_EQ(ListGaps(), "the form dat of 'TANK' is none of de_de");

    WriteUnit("de_de", R"("gender": "masculine", "name": "Panzer", "tutorial_description": "Ein Panzer")");

    EXPECT_NE(ListGaps().find("'TANK/tutorial_description', which en_us lacks"), std::string::npos);
}

TEST_F(RpkNouns, OfTheBaseLanguageHaveEveryForm) {
    WriteUnit("en_us", R"("name": "Tank", "forms": {}, "description": "A tank")");

    EXPECT_EQ(ListGaps(), "en_us lacks the form 'TANK/other'");
}
