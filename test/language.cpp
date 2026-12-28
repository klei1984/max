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

#include <SDL3/SDL.h>
#include <ft2build.h>
#include <gtest/gtest.h>
#include <unicode/messagepattern.h>
#include <unicode/plurrule.h>
#include <unicode/rbnf.h>
#include <unicode/uchar.h>
#include <unicode/ulocdata.h>
#include <unicode/ures.h>
#include <unicode/uset.h>
#include <unicode/utf8.h>
#include FT_FREETYPE_H

#include <algorithm>
#include <cstdio>
#include <iterator>
#include <map>
#include <memory>
#include <set>

#include "message.hpp"
#include "rpk/rpk_meta.hpp"
#include "rpk/rpk_pack.hpp"
#include "rpk/rpk_res.hpp"
#include "rpk/rpk_texts.hpp"
#include "test_main.hpp"

using LanguageTestLetters = std::set<UChar32>;

/* A name in a pattern, with the cases that the pattern tells apart by it. */
struct LanguageTestName {
    std::string name;
    UMessagePatternArgType type;
    std::set<std::string> cases;

    bool operator==(const LanguageTestName&) const = default;
};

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

    /* The messages that a language shows in its own words: its own, and what it takes from variants of the language. */
    static std::map<std::string, std::string> GetMessages(const std::string& tag) {
        const auto& texts = objects.at("language").at("").texts;
        std::map<std::string, std::string> messages;
        std::string variant = tag;

        while (Language_GetSubtag(variant) == Language_GetSubtag(tag)) {
            for (const auto& item : texts.at(variant)->at("messages").items()) {
                if (!item.value().get<std::string>().empty()) {
                    messages.emplace(item.key(), item.value().get<std::string>());
                }
            }

            variant = texts.at(variant)->value("fallback", "");
        }

        return messages;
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

static MessageTeam LanguageTest_GetTeam(const int64_t) { return {"Bordeaux", "", "red_team"}; }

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

/* Compares every text below a node with the one that the game finds at its place. */
static void LanguageTest_ExpectTexts(const Rpk::Json& node, const std::string& place, const Languages& languages) {
    for (const auto& item : node.items()) {
        const std::string item_place = place.empty() ? item.key() : place + "/" + item.key();

        if (item.value().is_structured()) {
            LanguageTest_ExpectTexts(item.value(), item_place, languages);

        } else if (item.value().is_string() && !item.value().get<std::string>().empty()) {
            EXPECT_EQ(languages.GetText(item_place), item.value().get<std::string>())
                << languages.GetLanguage() << " " << item_place;
        }
    }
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
        const std::map<std::string, std::string> messages = GetMessages(tag);
        Rpk::Json texts = Rpk::MergeTexts(objects, tag);

        ASSERT_TRUE(languages.SetLanguage(tag, resource)) << tag;

        for (const auto& item : base.items()) {
            const auto it = messages.find(item.key());
            const std::string text = (it != messages.end()) ? it->second : item.value().get<std::string>();

            if (arguments.at(item.key()).empty()) {
                EXPECT_EQ(languages.GetMessage(std::stoul(item.key(), nullptr, 16)), text) << tag << " " << item.key();
            }
        }

        texts.at("language").erase("messages");

        LanguageTest_ExpectTexts(texts, "", languages);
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

/* A letter is one unit wide. */
static int32_t LanguageTest_GetWidth(const char* const text) { return static_cast<int32_t>(SDL_utf8strlen(text)); }

/* The fonts draw numbers in every form that a field can get. */
TEST_F(LanguageFilesTest, FontsDrawNumbers) {
    static constexpr int64_t Numbers[] = {-1234, 1234, 123456, 1234567, 1234567890};
    static constexpr int32_t WidthMax{16};
    const std::vector<uint8_t> resource = LanguageTest_ReadTexts();
    LanguageTestLetters letters;
    Languages languages;
    FT_Library library;

    ASSERT_TRUE(languages.LoadIndex(resource));

    for (const std::string& tag : GetTags(false)) {
        languages.ReleaseFormatter();

        ASSERT_TRUE(TestMain_SetIcuLanguage(tag));
        ASSERT_TRUE(languages.SetLanguage(tag, resource)) << tag;

        for (const int64_t number : Numbers) {
            for (int32_t width = 1; width <= WidthMax; ++width) {
                LanguageTest_AddLetters(languages.FormatNumber(number, width, LanguageTest_GetWidth), letters);
            }
        }
    }

    languages.ReleaseFormatter();

    EXPECT_TRUE(TestMain_SetIcuLanguage("en_us"));

    ASSERT_EQ(FT_Init_FreeType(&library), 0);

    for (const char* const font : {"FONT1", "FONT2", "FONT5"}) {
        const std::string path = std::string(MAX_TESTS_GENERATED) + "/" + font + ".ttf";
        FT_Face face;

        ASSERT_EQ(FT_New_Face(library, path.c_str(), 0, &face), 0) << path;

        for (const UChar32 letter : letters) {
            EXPECT_NE(FT_Get_Char_Index(face, letter), 0u) << font << " lacks " << std::hex << letter;
        }

        FT_Done_Face(face);
    }

    FT_Done_FreeType(library);
}

/* The teams as the game names them if nobody typed a name for them, the last one a computer's. */
static MessageTeam LanguageTest_GetNamelessTeam(const int64_t team) {
    static constexpr const char* Colors[] = {"red_team", "green_team", "blue_team", "gray_team"};

    return {"", team == 3 ? "computer" : Colors[team], Colors[team]};
}

/* A team always has a name to show. */
TEST_F(LanguageFilesTest, TeamsHaveNames) {
    const std::vector<uint8_t> resource = LanguageTest_ReadTexts();
    Languages languages(LanguageTest_GetNamelessTeam);

    ASSERT_TRUE(languages.LoadIndex(resource));

    for (const std::string& tag : GetTags(false)) {
        std::set<std::string> names;

        languages.ReleaseFormatter();

        ASSERT_TRUE(TestMain_SetIcuLanguage(tag));
        ASSERT_TRUE(languages.SetLanguage(tag, resource)) << tag;

        for (int64_t team = 0; team < 4; ++team) {
            names.insert(languages.Format(Message(0xd226).AddTeam("team", team)));
            names.insert(languages.Format(Message(0xd699).AddTeam("team", team)));
        }

        EXPECT_EQ(names.size(), 5u) << tag;

        for (const std::string& name : names) {
            EXPECT_TRUE(!name.empty() && name.find_first_of("<_") == std::string::npos) << tag << " " << name;
        }
    }

    languages.ReleaseFormatter();

    EXPECT_TRUE(TestMain_SetIcuLanguage("en_us"));
}

/* The names in a pattern in their order. */
static std::vector<LanguageTestName> LanguageTest_ListNames(const std::string& text) {
    UErrorCode status = U_ZERO_ERROR;
    const icu::MessagePattern pattern(icu::UnicodeString::fromUTF8(text), nullptr, status);
    std::vector<size_t> open;
    std::vector<LanguageTestName> names;

    EXPECT_TRUE(U_SUCCESS(status)) << text;

    for (int32_t i = 0; i < pattern.countParts(); ++i) {
        const icu::MessagePattern::Part& part = pattern.getPart(i);
        std::string value;

        pattern.getSubstring(part).toUTF8String(value);

        if (part.getType() == UMSGPAT_PART_TYPE_ARG_START) {
            open.push_back(names.size());
            names.push_back({"", part.getArgType(), {}});

        } else if (part.getType() == UMSGPAT_PART_TYPE_ARG_NAME) {
            names[open.back()].name = value;

        } else if (part.getType() == UMSGPAT_PART_TYPE_ARG_SELECTOR) {
            names[open.back()].cases.insert(value);

        } else if (part.getType() == UMSGPAT_PART_TYPE_ARG_LIMIT) {
            open.pop_back();
        }
    }

    return names;
}

TEST(LanguageNamesTest, StandInAPatternWithTheirCases) {
    EXPECT_EQ(LanguageTest_ListNames("{unit_gender, select, feminine {a {place}} other {b}} {count, plural, =1 {c} "
                                     "other {# {unit_gen_cap}}}"),
              (std::vector<LanguageTestName>{{"unit_gender", UMSGPAT_ARG_TYPE_SELECT, {"feminine", "other"}},
                                             {"place", UMSGPAT_ARG_TYPE_NONE, {}},
                                             {"count", UMSGPAT_ARG_TYPE_PLURAL, {"=1", "other"}},
                                             {"unit_gen_cap", UMSGPAT_ARG_TYPE_NONE, {}}}));
}

/* What a name in a pattern shows of its argument, empty for the argument itself. The color of a team has the fields and
 * forms of a noun. */
static std::string LanguageTest_GetSuffix(const std::string& name) {
    static constexpr std::string_view Color{"color_"};
    const std::string base = name.ends_with("_cap") ? name.substr(0, name.size() - 4) : name;
    const size_t position = base.find('_');
    const std::string suffix = (position != std::string::npos) ? base.substr(position + 1) : std::string();

    return suffix.starts_with(Color) ? suffix.substr(Color.size()) : suffix;
}

TEST(LanguageNamesTest, EndInWhatTheyShow) {
    EXPECT_EQ(LanguageTest_GetSuffix("unit"), "");
    EXPECT_EQ(LanguageTest_GetSuffix("unit_cap"), "");
    EXPECT_EQ(LanguageTest_GetSuffix("unit_gender"), "gender");
    EXPECT_EQ(LanguageTest_GetSuffix("unit_count_few_cap"), "count_few");
    EXPECT_EQ(LanguageTest_GetSuffix("team_color"), "color");
    EXPECT_EQ(LanguageTest_GetSuffix("team_color_gender"), "gender");
}

/* A message chooses its words by the genders of its language, and names things in the forms that the language declares.
 * Any other form would show the name as it is. */
TEST_F(LanguageFilesTest, MessagesKnowTheGrammarOfTheirLanguage) {
    static const std::set<std::string> Nouns = {"noun", "unit", "team"};
    static const std::set<std::string> Fields = {"", "gender", "type", "serial", "mark", "named", "color"};
    const auto& arguments = objects.at("language").at("").data->at("arguments");

    for (const auto& [tag, content] : objects.at("language").at("").texts) {
        const auto& genders = content->at("grammar").at("genders");
        const auto& forms = content->at("grammar").at("forms");

        for (const auto& [key, message] : GetMessages(tag)) {
            for (const auto& [name, type, cases] : LanguageTest_ListNames(message)) {
                const std::string suffix = LanguageTest_GetSuffix(name);

                for (const std::string& gender : cases) {
                    EXPECT_TRUE(suffix != "gender" || gender == "other" ||
                                std::find(genders.begin(), genders.end(), gender) != genders.end())
                        << tag << " " << key << ": " << gender;
                }

                EXPECT_TRUE(!Nouns.contains(arguments.at(key).value(name.substr(0, name.find('_')), "")) ||
                            Fields.contains(suffix) || suffix.starts_with("serial_") || forms.contains(suffix))
                    << tag << " " << key << ": " << name;
            }
        }
    }
}

/* The values that CLDR lists for a grammatical feature of the nouns of a language. */
static std::set<std::string> LanguageTest_GetFeature(const std::string& tag, const std::string& feature) {
    UErrorCode status = U_ZERO_ERROR;
    UResourceBundle* const bundle = ures_openDirect(nullptr, "grammaticalFeatures", &status);
    std::set<std::string> values;

    for (const std::string& key :
         std::vector<std::string>{"grammaticalData", "features", Language_GetSubtag(tag), "nominal", feature, "_"}) {
        ures_getByKey(bundle, key.c_str(), bundle, &status);
    }

    for (int32_t i = 0; U_SUCCESS(status) && i < ures_getSize(bundle); ++i) {
        int32_t length = 0;
        const UChar* const text = ures_getStringByIndex(bundle, i, &length, &status);
        std::string value;

        icu::UnicodeString(text, length).toUTF8String(value);
        values.insert(value);
    }

    ures_close(bundle);

    return values;
}

/* The categories that a language sorts counts into, or the ordinal numbers. */
static std::set<std::string> LanguageTest_GetPluralCategories(const std::string& tag,
                                                              const UPluralType type = UPLURAL_TYPE_CARDINAL) {
    UErrorCode status = U_ZERO_ERROR;
    const std::unique_ptr<icu::PluralRules> rules(icu::PluralRules::forLocale(icu::Locale(tag.c_str()), type, status));
    const std::unique_ptr<icu::StringEnumeration> keywords(rules->getKeywords(status));
    std::set<std::string> categories;

    for (const icu::UnicodeString* keyword = keywords->snext(status); keyword; keyword = keywords->snext(status)) {
        std::string category;

        keyword->toUTF8String(category);
        categories.insert(category);
    }

    EXPECT_TRUE(U_SUCCESS(status)) << tag << ": " << u_errorName(status);

    return categories;
}

/* A plural has a text for every category of its language and for no other, besides texts for single numbers. */
TEST_F(LanguageFilesTest, PluralsHaveTheCategoriesOfTheirLanguage) {
    for (const std::string& tag : GetTags(false)) {
        ASSERT_TRUE(TestMain_SetIcuLanguage(tag));

        const std::map<UMessagePatternArgType, std::set<std::string>> categories = {
            {UMSGPAT_ARG_TYPE_PLURAL, LanguageTest_GetPluralCategories(tag)},
            {UMSGPAT_ARG_TYPE_SELECTORDINAL, LanguageTest_GetPluralCategories(tag, UPLURAL_TYPE_ORDINAL)}};

        for (const auto& [key, message] : GetMessages(tag)) {
            for (const auto& [name, type, cases] : LanguageTest_ListNames(message)) {
                if (categories.contains(type)) {
                    std::set<std::string> shown;

                    for (const std::string& category : cases) {
                        if (!category.starts_with("=")) {
                            shown.insert(category);
                        }
                    }

                    EXPECT_EQ(shown, categories.at(type)) << tag << " " << key << ": " << name;
                }
            }
        }
    }

    EXPECT_TRUE(TestMain_SetIcuLanguage("en_us"));
}

/* CLDR knows the cases and categories of each form, and a message shows the form. */
TEST_F(LanguageFilesTest, FormsSuitTheirLanguage) {
    for (const auto& [tag, content] : objects.at("language").at("").texts) {
        ASSERT_TRUE(TestMain_SetIcuLanguage(tag));

        const std::set<std::string> grammatical_cases = LanguageTest_GetFeature(tag, "case");
        const std::set<std::string> categories = LanguageTest_GetPluralCategories(tag);
        std::set<std::string> shown;

        for (const auto& [key, message] : GetMessages(tag)) {
            for (const LanguageTestName& name : LanguageTest_ListNames(message)) {
                shown.insert(LanguageTest_GetSuffix(name.name));
            }
        }

        for (const auto& form : content->at("grammar").at("forms").items()) {
            const std::string grammatical_case = form.value().value("case", "");
            const std::string category = form.value().value("count", "");

            EXPECT_TRUE(grammatical_case.empty() || grammatical_cases.contains(grammatical_case))
                << tag << " " << form.key();
            EXPECT_TRUE(category.empty() || categories.contains(category)) << tag << " " << form.key();
            EXPECT_TRUE(shown.contains(form.key())) << tag << " " << form.key() << " is in no message";
        }
    }

    EXPECT_TRUE(TestMain_SetIcuLanguage("en_us"));
}

/* The number rules of a language compile, and each rule set that a message can name shows what its examples say. */
TEST_F(LanguageFilesTest, NumberRulesShowTheirExamples) {
    const std::vector<uint8_t> resource = LanguageTest_ReadTexts();

    for (const auto& [tag, content] : objects.at("language").at("").texts) {
        if (content->contains("numberRules")) {
            const auto& examples = content->at("numberRuleExamples");
            Language language(tag);
            UErrorCode status = U_ZERO_ERROR;
            UParseError error;

            ASSERT_TRUE(TestMain_SetIcuLanguage(tag));
            ASSERT_TRUE(language.Load(resource)) << tag;

            const icu::RuleBasedNumberFormat format(icu::UnicodeString::fromUTF8(language.GetNumberRules()),
                                                    icu::Locale(tag.c_str()), error, status);

            ASSERT_TRUE(U_SUCCESS(status)) << tag << ": " << u_errorName(status);

            for (const auto& rule : content->at("numberRules").items()) {
                EXPECT_TRUE(rule.key().starts_with("%%") || examples.contains(rule.key()))
                    << tag << " " << rule.key() << " has no examples";
            }

            for (const auto& rule : examples.items()) {
                for (const auto& example : rule.value().items()) {
                    const int64_t number = std::stoll(example.key());
                    icu::UnicodeString text;
                    icu::FieldPosition position;
                    std::string shown;

                    status = U_ZERO_ERROR;
                    format.format(number, icu::UnicodeString::fromUTF8(rule.key()), text, position, status);
                    text.toUTF8String(shown);

                    EXPECT_TRUE(U_SUCCESS(status)) << tag << " " << rule.key() << ": " << u_errorName(status);
                    EXPECT_EQ(shown, example.value().get<std::string>()) << tag << " " << rule.key() << " " << number;
                }
            }
        }
    }

    EXPECT_TRUE(TestMain_SetIcuLanguage("en_us"));
}

/* An apostrophe before a brace would quote it, two stand for one that is shown. */
TEST_F(LanguageFilesTest, NoApostropheStandsBeforeABrace) {
    for (const auto& [tag, content] : objects.at("language").at("").texts) {
        for (const auto& item : content->at("messages").items()) {
            std::string text = item.value().get<std::string>();

            for (size_t pair = text.find("''"); pair != std::string::npos; pair = text.find("''", pair)) {
                text.erase(pair, 2);
            }

            EXPECT_TRUE(text.find("'{") == std::string::npos && text.find("'}") == std::string::npos)
                << tag << " " << item.key();
        }
    }
}
