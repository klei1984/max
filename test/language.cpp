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

#include "language.hpp"

#include <ft2build.h>
#include <gtest/gtest.h>
#include <unicode/uchar.h>
#include <unicode/ulocdata.h>
#include <unicode/uset.h>
#include <unicode/utf8.h>
#include FT_FREETYPE_H

#include <cstdio>
#include <iterator>
#include <set>

#include "message.hpp"
#include "rpk/rpk_meta.hpp"
#include "rpk/rpk_pack.hpp"
#include "rpk/rpk_res.hpp"
#include "rpk/rpk_texts.hpp"
#include "test_main.hpp"

using LanguageTestLetters = std::set<UChar32>;

static Rpk::Part LanguageTest_MakePart(const std::string& name, const std::string& text) {
    return {name, std::vector<uint8_t>(text.begin(), text.end())};
}

/* A text resource with a chain of three languages, one that is not complete, and two that only the index knows. */
static std::vector<uint8_t> LanguageTest_MakeResource() {
    const std::vector<Rpk::Part> parts = {
        LanguageTest_MakePart("index", R"json([{"tag": "en_us", "name": "English", "complete": true},
            {"tag": "es_es", "name": "Español", "fallback": "en_us", "complete": true},
            {"tag": "es_419", "name": "Español (Latinoamérica)", "fallback": "es_es", "complete": false},
            {"tag": "de_de", "name": "Deutsch", "fallback": "en_us", "complete": true},
            {"tag": "sr_latn_rs", "name": "Srpski", "fallback": "en_us", "complete": true}])json"),
        LanguageTest_MakePart("en_us", R"({
            "language": {"messages": {"0001": "One", "0002": "Two", "0003": "Three", "0004": ""}},
            "clan": {"Clan A": {"name": "The Chosen", "description": "Description"}},
            "subtitle": {"intro": {"captions": ["First", "Second"]}}})"),
        LanguageTest_MakePart("es_es", R"({
            "language": {"messages": {"0001": "Uno", "0002": "Dos", "0003": ""}},
            "clan": {"Clan A": {"name": "Los Elegidos", "description": ""}}})"),
        LanguageTest_MakePart("es_419", R"({"language": {"messages": {"0001": "Un"}}})"),
    };
    std::vector<uint8_t> resource;
    std::string error;

    EXPECT_TRUE(Rpk::PackParts(parts, resource, error)) << error;

    return resource;
}

class LanguageTest : public ::testing::Test {
protected:
    void SetUp() override { ASSERT_TRUE(languages.LoadIndex(resource)); }

    const std::vector<uint8_t> resource = LanguageTest_MakeResource();
    Languages languages;
};

TEST_F(LanguageTest, IndexListsTheLanguages) {
    ASSERT_EQ(languages.GetIndex().size(), 5u);
    EXPECT_EQ(languages.GetIndex()[0].fallback, "");
    EXPECT_EQ(languages.GetIndex()[2].tag, "es_419");
    EXPECT_EQ(languages.GetIndex()[2].name, "Español (Latinoamérica)");
    EXPECT_EQ(languages.GetIndex()[2].fallback, "es_es");
    EXPECT_FALSE(languages.GetIndex()[2].is_complete);
    EXPECT_EQ(languages.GetChain("es_419"), (std::vector<std::string>{"es_419", "es_es", "en_us"}));
    EXPECT_TRUE(languages.GetChain("fr_fr").empty());
    EXPECT_EQ(languages.GetLanguage(), "");
}

TEST_F(LanguageTest, TextsFallBack) {
    ASSERT_TRUE(languages.SetLanguage("es_419", resource));
    EXPECT_EQ(languages.GetLanguage(), "es_419");
    EXPECT_EQ(languages.GetMessage(0x0001), "Un");
    EXPECT_EQ(languages.GetMessage(0x0002), "Dos");
    EXPECT_EQ(languages.GetMessage(0x0003), "Three");
    EXPECT_EQ(languages.GetText("clan/Clan A/name"), "Los Elegidos");
    EXPECT_EQ(languages.GetText("clan/Clan A/description"), "Description");
}

TEST_F(LanguageTest, NamesWhatNoLanguageHas) {
    ASSERT_TRUE(languages.SetLanguage("es_es", resource));
    EXPECT_EQ(languages.GetMessage(0x0004), "");
    EXPECT_EQ(languages.GetMessage(0xffff), "");
    EXPECT_EQ(languages.GetMessage(0x12ab), "<missing string 12ab>");
    EXPECT_EQ(languages.GetText("clan/Clan B/name"), "");
    EXPECT_EQ(languages.FindLanguage("clan/Clan B/name"), nullptr);
}

TEST_F(LanguageTest, CaptionsBelongToOneLanguage) {
    ASSERT_TRUE(languages.SetLanguage("es_es", resource));

    const Language* const language = languages.FindLanguage("subtitle/intro/captions/0");

    ASSERT_NE(language, nullptr);
    EXPECT_EQ(language->GetTag(), "en_us");
    ASSERT_NE(language->FindText("subtitle/intro/captions/1"), nullptr);
    EXPECT_EQ(*language->FindText("subtitle/intro/captions/1"), "Second");
    EXPECT_EQ(language->FindText("subtitle/intro/captions/2"), nullptr);
}

TEST_F(LanguageTest, TextsOutliveAChange) {
    ASSERT_TRUE(languages.SetLanguage("es_es", resource));

    const char* const message = languages.GetMessage(0x0001).c_str();

    ASSERT_TRUE(languages.SetLanguage("en_us", resource));
    EXPECT_EQ(languages.GetMessage(0x0001), "One");
    EXPECT_STREQ(message, "Uno");

    ASSERT_TRUE(languages.SetLanguage("es_es", resource));
    EXPECT_EQ(languages.GetMessage(0x0001).c_str(), message);
}

TEST_F(LanguageTest, KeepsTheLanguageWhenAnotherIsDamaged) {
    ASSERT_TRUE(languages.SetLanguage("es_es", resource));
    EXPECT_FALSE(languages.SetLanguage("de_de", resource));
    EXPECT_FALSE(languages.SetLanguage("fr_fr", resource));
    EXPECT_EQ(languages.GetLanguage(), "es_es");
    EXPECT_EQ(languages.GetMessage(0x0001), "Uno");
}

TEST_F(LanguageTest, TheTagOfALanguageSelectsIt) {
    EXPECT_EQ(languages.Select("es_419", {"de_DE"}), "es_419");
    EXPECT_EQ(languages.Select("de_de", {}), "de_de");
}

TEST_F(LanguageTest, AnyOtherValueFollowsTheSystem) {
    EXPECT_EQ(languages.Select("", {"de_DE"}), "de_de");
    EXPECT_EQ(languages.Select("en-US", {"de_AT", "es_ES"}), "de_de");
    EXPECT_EQ(languages.Select("", {"es_MX"}), "es_es");
    EXPECT_EQ(languages.Select("", {"fr_FR", "es_ES"}), "es_es");
    EXPECT_EQ(languages.Select("", {"sr_Latn_RS"}), "sr_latn_rs");
    EXPECT_EQ(languages.Select("", {"en_GB"}), "en_us");
    EXPECT_EQ(languages.Select("", {"ja_JP"}), "en_us");
    EXPECT_EQ(languages.Select("", {"de"}), "de_de");
    EXPECT_EQ(languages.Select("", {}), "en_us");
}

TEST(LanguageSubtagTest, NamesTheLanguageAlone) {
    EXPECT_EQ(Language_GetSubtag("sr_latn_rs"), "sr");
    EXPECT_EQ(Language_GetSubtag("es_419"), "es");
    EXPECT_EQ(Language_GetSubtag("en"), "en");
}

/* Every text file of the source tree with the data that it belongs to. */
class LanguageFilesTest : public ::testing::Test {
protected:
    static void SetUpTestSuite() {
        const std::filesystem::path assets(MAX_TESTS_ASSETS);
        std::vector<std::filesystem::path> scanned;
        Rpk::Meta meta;

        reader = new Rpk::JsonReader;

        if (Rpk::LoadMeta(assets / "resources.json", meta, error)) {
            for (const Rpk::Resource& patch : meta.resources) {
                if (patch.kind == Rpk::ContentKind::Texts &&
                    Rpk::LoadTextObjects(meta.base_dir, patch.sources, *reader, objects, scanned, error) &&
                    Rpk::CheckTexts(objects, missing, error)) {
                    is_loaded = true;
                }
            }
        }
    }

    static void TearDownTestSuite() {
        objects.clear();
        delete reader;
        reader = nullptr;
    }

    void SetUp() override { ASSERT_TRUE(is_loaded) << error; }

    /* The tags of the languages, or only those of the complete ones. */
    static std::vector<std::string> GetTags(const bool only_complete) {
        std::vector<std::string> tags;

        for (const auto& [tag, text] : objects.at("language").at("").texts) {
            if (!only_complete || text->at("complete").get<bool>()) {
                tags.push_back(tag);
            }
        }

        return tags;
    }

    static Rpk::JsonReader* reader;
    static Rpk::TextObjects objects;
    static std::vector<Rpk::MissingText> missing;
    static std::string error;
    static bool is_loaded;
};

Rpk::JsonReader* LanguageFilesTest::reader;
Rpk::TextObjects LanguageFilesTest::objects;
std::vector<Rpk::MissingText> LanguageFilesTest::missing;
std::string LanguageFilesTest::error;
bool LanguageFilesTest::is_loaded;

/* The packer checks every file against its schema and its data, and the keys, names and paths, as it reads them. */
TEST_F(LanguageFilesTest, CompleteLanguagesLackNothing) {
    std::set<std::string> complete;

    for (const std::string& tag : GetTags(true)) {
        complete.insert(tag);
    }

    EXPECT_TRUE(complete.contains("en_us"));

    for (const Rpk::MissingText& text : missing) {
        EXPECT_FALSE(complete.contains(text.tag)) << text.tag << " lacks " << text.type << " " << text.item;
    }
}

static void LanguageTest_AddLetters(const std::string& text, LanguageTestLetters& letters) {
    const auto data = reinterpret_cast<const uint8_t*>(text.data());
    const int32_t length = static_cast<int32_t>(text.size());

    for (int32_t i = 0; i < length;) {
        UChar32 letter;

        U8_NEXT(data, i, length, letter);

        if (letter < 0 || u_charType(letter) != U_CONTROL_CHAR) {
            letters.insert(letter);
        }
    }
}

static void LanguageTest_AddLetters(const Rpk::Json& node, LanguageTestLetters& letters) {
    if (node.is_string()) {
        LanguageTest_AddLetters(node.get<std::string>(), letters);

    } else if (node.is_structured()) {
        for (const Rpk::Json& value : node) {
            LanguageTest_AddLetters(value, letters);
        }
    }
}

/* The letters that a language writes with, their capitals and its quotation marks. */
static LanguageTestLetters LanguageTest_GetAlphabet(const std::string& tag) {
    static constexpr ULocaleDataDelimiterType Quotes[] = {ULOCDATA_QUOTATION_START, ULOCDATA_QUOTATION_END,
                                                          ULOCDATA_ALT_QUOTATION_START, ULOCDATA_ALT_QUOTATION_END};
    LanguageTestLetters letters;
    UErrorCode status = U_ZERO_ERROR;
    ULocaleData* const data = ulocdata_open(tag.c_str(), &status);
    USet* const set = ulocdata_getExemplarSet(data, nullptr, 0, ULOCDATA_ES_STANDARD, &status);

    for (int32_t i = 0; U_SUCCESS(status) && i < uset_getItemCount(set); ++i) {
        UChar text[16];
        UChar32 first;
        UChar32 last;
        const int32_t length = uset_getItem(set, i, &first, &last, text, std::size(text), &status);

        for (UChar32 letter = first; length == 0 && letter <= last; ++letter) {
            letters.insert(letter);
            letters.insert(u_toupper(letter));
        }
    }

    for (const ULocaleDataDelimiterType quote : Quotes) {
        UChar text[16];
        const int32_t length = ulocdata_getDelimiter(data, quote, text, std::size(text), &status);

        for (int32_t i = 0; U_SUCCESS(status) && i < length; ++i) {
            letters.insert(text[i]);
        }
    }

    EXPECT_TRUE(U_SUCCESS(status)) << tag << ": " << u_errorName(status);

    uset_close(set);
    ulocdata_close(data);

    return letters;
}

/* A text file never shows the box of a missing glyph, and a complete language can write any word of its own. */
TEST_F(LanguageFilesTest, FontsDrawEveryLetter) {
    FT_Library library;

    ASSERT_EQ(FT_Init_FreeType(&library), 0);

    for (const char* const font : {"FONT1", "FONT2", "FONT5"}) {
        const std::string path = std::string(MAX_TESTS_GENERATED) + "/" + font + ".ttf";
        FT_Face face;

        ASSERT_EQ(FT_New_Face(library, path.c_str(), 0, &face), 0) << path;

        for (const std::string& tag : GetTags(false)) {
            LanguageTestLetters letters;

            LanguageTest_AddLetters(Rpk::MergeTexts(objects, tag), letters);
            LanguageTest_AddLetters(objects.at("language").at("").texts.at(tag)->at("name"), letters);

            for (const UChar32 letter : letters) {
                EXPECT_TRUE(letter >= 0 && FT_Get_Char_Index(face, letter) != 0)
                    << font << " lacks a letter of " << tag << ": " << std::hex << letter;
            }
        }

        for (const std::string& tag : GetTags(true)) {
            ASSERT_TRUE(TestMain_SetIcuLanguage(tag));

            for (const UChar32 letter : LanguageTest_GetAlphabet(tag)) {
                EXPECT_NE(FT_Get_Char_Index(face, letter), 0u)
                    << font << " lacks a letter of the alphabet of " << tag << ": " << std::hex << letter;
            }
        }

        FT_Done_Face(face);
    }

    FT_Done_FreeType(library);
}

/* The text resource of the build tree, empty if there is none. */
static std::vector<uint8_t> LanguageTest_ReadTexts() {
    std::vector<uint8_t> image;
    std::vector<uint8_t> resource;
    std::vector<Rpk::ResEntry> entries;
    std::string error;

    EXPECT_TRUE(Rpk::ReadFile(MAX_TESTS_PATCHES, image, error) && Rpk::ParseRes(image, entries, error)) << error;

    for (const auto& entry : entries) {
        if (entry.name == "SC_TEXT") {
            resource = entry.data;
        }
    }

    return resource;
}

static MessageTeam LanguageTest_GetTeam(const int64_t) { return {"Bordeaux", ""}; }

/* A message with a value for each argument that the catalog declares, and with a number for every quantity. */
static Message LanguageTest_MakeMessage(const std::string& key, const Rpk::Json& arguments, const int64_t number) {
    Message message(std::stoul(key, nullptr, 16));

    for (const auto& item : arguments.items()) {
        const std::string type = item.value().get<std::string>();

        if (type == "integer") {
            message.AddInteger(item.key(), number);

        } else if (type == "index") {
            message.AddIndex(item.key(), number);

        } else if (type == "text") {
            message.AddText(item.key(), "text");

        } else if (type == "noun") {
            message.AddNoun(item.key(), "TANK");

        } else if (type == "unit") {
            message.AddUnit(item.key(), {"TANK", 5, 2, ""});

        } else if (type == "team") {
            message.AddTeam(item.key(), 0);

        } else if (type == "point") {
            message.AddPoint(item.key(), {16, 22});

        } else if (type == "list") {
            message.AddList(item.key(), {});
        }
    }

    return message;
}

/* What PATCHES.RES holds is what the source files say, or what the fallbacks say where a file has no text. A message
 * without arguments has no quotes, so its text is its pattern. */
TEST_F(LanguageFilesTest, TheGameReadsEveryText) {
    const std::vector<uint8_t> resource = LanguageTest_ReadTexts();
    const auto& arguments = objects.at("language").at("").data->at("arguments");
    const auto& base = objects.at("language").at("").texts.at("en_us")->at("messages");
    Languages languages;

    ASSERT_TRUE(languages.LoadIndex(resource));
    ASSERT_EQ(languages.GetIndex().size(), GetTags(false).size());

    for (const std::string& tag : GetTags(false)) {
        const auto& messages = objects.at("language").at("").texts.at(tag)->at("messages");
        const auto& mission = objects.at("mission").at("campaign0001").texts.at(tag);

        ASSERT_TRUE(languages.SetLanguage(tag, resource)) << tag;

        for (const auto& item : base.items()) {
            const Rpk::Json& text = messages.contains(item.key()) ? messages.at(item.key()) : item.value();

            if (arguments.at(item.key()).empty()) {
                EXPECT_EQ(languages.GetMessage(std::stoul(item.key(), nullptr, 16)), text.get<std::string>())
                    << tag << " " << item.key();
            }
        }

        EXPECT_EQ(languages.GetText("mission/campaign0001/intro"), mission->at("intro").get<std::string>()) << tag;
    }
}

/* Every pattern is right in its language and names only arguments that the catalog declares, in ways that fit their
 * types. */
TEST_F(LanguageFilesTest, EveryMessageFormats) {
    static constexpr int64_t Numbers[] = {0, 1, 2, 5, 1000000};
    const std::vector<uint8_t> resource = LanguageTest_ReadTexts();
    const auto& arguments = objects.at("language").at("").data->at("arguments");
    Languages languages(LanguageTest_GetTeam);

    ASSERT_TRUE(languages.LoadIndex(resource));

    for (const std::string& tag : GetTags(false)) {
        languages.ReleaseFormatter();

        ASSERT_TRUE(TestMain_SetIcuLanguage(tag));
        ASSERT_TRUE(languages.SetLanguage(tag, resource)) << tag;

        for (const auto& item : arguments.items()) {
            for (const int64_t number : Numbers) {
                const std::string text = languages.Format(LanguageTest_MakeMessage(item.key(), item.value(), number));

                EXPECT_FALSE(text.starts_with("<format error") || text.starts_with("<missing string"))
                    << tag << " " << item.key() << ": " << text;
            }
        }
    }

    languages.ReleaseFormatter();

    EXPECT_TRUE(TestMain_SetIcuLanguage("en_us"));
}

/* An apostrophe before a brace would quote it. */
TEST_F(LanguageFilesTest, NoApostropheStandsBeforeABrace) {
    for (const auto& [tag, content] : objects.at("language").at("").texts) {
        for (const auto& item : content->at("messages").items()) {
            const std::string text = item.value().get<std::string>();

            EXPECT_TRUE(text.find("'{") == std::string::npos && text.find("'}") == std::string::npos)
                << tag << " " << item.key();
        }
    }
}
