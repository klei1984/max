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

#include <SDL3/SDL.h>
#include <gtest/gtest.h>
#include <unicode/locid.h>
#include <unicode/msgfmt.h>

#include "language.hpp"
#include "message.hpp"
#include "rpk/rpk_json.hpp"
#include "rpk/rpk_pack.hpp"
#include "smartfile.hpp"
#include "test_main.hpp"

enum : uint32_t {
    MESSAGE_CONTACT = 0x0001,
    MESSAGE_REACTION = 0x0002,
    MESSAGE_REPORT = 0x0003,
    MESSAGE_NEW_UNITS = 0x0004,
    MESSAGE_TEAM_LEFT = 0x0005,
    MESSAGE_UPGRADE = 0x0006,
    MESSAGE_TURNS = 0x0007,
    MESSAGE_PLACE = 0x0008,
    MESSAGE_READY = 0x0009,
    MESSAGE_ALL_READY = 0x000a,
    MESSAGE_A_UNIT = 0x000b,
    MESSAGE_LIST_FACTS = 0x000c,
    MESSAGE_AMOUNT = 0x000d,
    MESSAGE_ROUNDED = 0x000e,
    MESSAGE_QUEUE = 0x000f,
    MESSAGE_QUOTES = 0x0010,
    MESSAGE_KEY_HINT = 0x0011,
    MESSAGE_CANNOT = 0x0012,
    MESSAGE_ENDINGS = 0x0013,
    MESSAGE_TURN_BEGINS = 0x0014,
    MESSAGE_RESTARTED = 0x0015,
    MESSAGE_CAPTURED = 0x0016,
    MESSAGE_TWO_NUMBERS = 0x0017,
    MESSAGE_OTHERS = 0x0018,
    MESSAGE_IDENTITY = 0x0019,
    MESSAGE_CHANGE = 0x001a,
    MESSAGE_COLOR = 0x001b,
    MESSAGE_BROKEN = 0x0020,
    MESSAGE_WRONG_FORM = 0x0021,
    MESSAGE_WRONG_CAPITAL = 0x0022,
    MESSAGE_WRONG_PLURAL = 0x0023,
    MESSAGE_WRONG_FIELD = 0x0024,
    MESSAGE_NUMBERED = 0x0025,
    MESSAGE_WRONG_RULE = 0x0026,
};

static constexpr const char* MessagesTest_English = R"json({
    "language": {
        "numberRules": {
            "%an": "0: a; 8: an; 9: a; 11: an; 12: a; 18: an; 19: a; 80: an; 90: a; 100: <<; 1000: <<; 1000000: <<;"
        },
        "messages": {
            "0001": "Enemy {unit} in radar range.",
            "0002": "{unit} at [{place}] reacting to enemy {enemy} at [{target}].",
            "0003": "Begin turn {turn}.\n{units_cap} {total, plural, one {is} other {are}} available this turn.",
            "0004": "{count, plural, one {a new {unit_one}} other {# new {unit_other}}}",
            "0005": "{team} has left the game.",
            "0006": "{unit} upgraded to mark {unit_mark} for {amount} raw material.",
            "0007": "{count, plural, one {# turn} other {# turns}}",
            "0008": "{place, selectordinal, one {#st} two {#nd} few {#rd} other {#th}} place",
            "0009": "{unit_cap} is ready.",
            "000a": "{units_cap} are ready.",
            "000b": "a {unit_one}",
            "000c": "{units_count} {units_gender}",
            "000d": "{number}",
            "000e": "{number, number, ::precision-integer}",
            "000f": "Waiting in {count_an} {count} turn queue.",
            "0010": "It''s {name}'s turn: '{'{turn}'}'",
            "0011": "Press '{F1}', it''s free.",
            "0012": "Can't open 'x'",
            "0017": "{days, plural, one {# day} other {{units, plural, one {''#'' unit} other {# units}} in # days}}",
            "0018": "{count, plural, offset:1 =1 {you} one {you and # other of {count}} other {you and # others}}",
            "0019": "{unit} is {unit_type} {unit_serial}.",
            "001a": "{total} ({change, number, ::sign-always} / turn)",
            "001b": "{team} is the {team_color}.",
            "0020": "{count, plural, one {broken}",
            "0021": "{name_acc}",
            "0022": "{count_cap}",
            "0023": "{name, plural, other {#}}",
            "0024": "{noun_gender} {name_gender}",
            "0025": "{0}",
            "0026": "{turn}{turn_loc}",
            "1ed9": "{name} {serial}"
        },
        "nouns": {"green_team": {"name": "Green Team"}, "red_team": {"name": "Red Team"}}
    },
    "unit": {
        "CORVETTE": {"name": "Corvette", "forms": {"one": "corvette", "other": "corvettes"}},
        "SCOUT": {"name": "Scout", "forms": {"one": "scout", "other": "scouts"}},
        "TANK": {"name": "Tank", "forms": {"one": "tank", "other": "tanks"}}
    }})json";

/* Has no rule sets, and takes the one of its fallback. */
static constexpr const char* MessagesTest_British = R"json({
    "language": {
        "messages": {
            "0008": "",
            "000f": "{count_an_cap} {count} turn queue."
        },
        "nouns": {"green_team": {"name": "Emerald Team"}}
    },
    "unit": {
        "SCOUT": {"name": "Scout Car", "forms": {"one": "scout car", "other": "scout cars"}}
    }})json";

static constexpr const char* MessagesTest_German = R"json({
    "language": {
        "messages": {
            "0001": "{unit_gender, select, masculine {Feindlicher} feminine {Feindliche} other {Feindliches}} )json"
                                                   R"json({unit_nom} in Radarreichweite gesichtet.",
            "0003": "Runde {turn}.\nIn dieser Runde {total, plural, one {ist} other {sind}} {units} )json"
                                                   R"json(verfügbar.",
            "0004": "{count, plural, one {{unit_gender, select, masculine {ein neuer} feminine {eine neue} )json"
                                                   R"json(other {ein neues}} )json"
                                                   R"json({unit_nom}} other {# neue {unit_nom_pl}}}",
            "000c": "{units_count} {units_gender}",
            "000e": "{number, number, ::precision-integer}"
        }
    },
    "unit": {
        "CORVETTE": {"gender": "feminine", "name": "Korvette", "forms": {"nom": "Korvette", "nom_pl": "Korvetten"}},
        "SUBMARNE": {"gender": "neuter", "name": "U-Boot", "forms": {"nom": "U-Boot", "nom_pl": "U-Boote"}},
        "TANK": {"gender": "masculine", "name": "Panzer", "forms": {"nom": "Panzer", "nom_pl": "Panzer"}}
    }})json";

static constexpr const char* MessagesTest_Russian =
    R"json({
    "language": {
        "messages": {
            "0001": "{unit_gender, select, feminine {Обнаружена вражеская} neuter {Обнаружено вражеское} )json"
    R"json(other {Обнаружен вражеский}} {unit_nom} в зоне действия радара.",
            "0004": "{count, plural, )json"
    R"json(=1 {{unit_gender, select, feminine {новая} neuter {новое} other {новый}} {unit_nom}} )json"
    R"json(one {# {unit_gender, select, feminine {новая} neuter {новое} other {новый}} {unit_nom}} )json"
    R"json(few {# {unit_gender, select, feminine {новые} other {новых}} {unit_count_few}} )json"
    R"json(many {# новых {unit_count_many}} other {# новых {unit_count_few}}}",
            "001b": "Из игры {team_color_gender, select, feminine {вышла} other {вышел}} {team_color_nom}."
        },
        "nouns": {"green_team": {"gender": "feminine", "name": "Зеленая команда", )json"
    R"json("forms": {"nom": "зеленая команда"}}}
    },
    "unit": {
        "SUBMARNE": {"gender": "feminine", "name": "Подводная лодка",
            "forms": {"nom": "подводная лодка", "count_few": "подводные лодки", "count_many": "подводных лодок"}},
        "TANK": {"gender": "masculine", "name": "Танк",
            "forms": {"nom": "танк", "count_few": "танка", "count_many": "танков"}}
    }})json";

static constexpr const char* MessagesTest_Polish = R"json({
    "language": {
        "messages": {
            "0007": "{count, plural, one {# tura} few {# tury} many {# tur} other {# tury}}"
        }
    }})json";

/* The rule sets give a number the article before it and the endings of "in" and "with". */
static constexpr const char* MessagesTest_Hungarian =
    R"json({
    "language": {
        "numberRules": {
            "%az": "-x: a; 0: a; 1: az; 2: a; 5: az; 6: a; 50: az; 60: a; 200: <<; 1000: az; 2000: <<; )json"
    R"json(1000000: az; 2000000: <<; 1000000000: az; 2000000000: <<;",
            "%ban": "-x: >>; 0: ban; 1: ben; 2: ben; 3: ban; 4: ben; 5: ben; 6: ban; 7: ben; 8: ban; 9: ben; )json"
    R"json(10: ben; 11: >>; 20: ban; 21: >>; 30: ban; 31: >>; 40: ben; 41: >>; 50: ben; 51: >>; )json"
    R"json(60: ban; 61: >>; 70: ben; 71: >>; 80: ban; 81: >>; 90: ben; 91: >>; )json"
    R"json(100: >%%ban-100>; 1000: >%%ban-1000>; 1000000: >%%ban-1000000>; 1000000000: >%%ban-1000000000>;",
            "%%ban-100": "0: ban; 1: =%ban=;",
            "%%ban-1000": "0: ben; 1: =%ban=;",
            "%%ban-1000000": "0: ban; 1: =%ban=;",
            "%%ban-1000000000": "0: ban; 1: =%ban=;",
            "%val": "-x: >>; 0: val; 1: gyel; 2: vel; 3: mal; 4: gyel; 5: tel; 6: tal; 7: tel; 8: cal; 9: cel; )json"
    R"json(10: zel; 11: >>; 20: szal; 21: >>; 30: cal; 31: >>; 40: nel; 41: >>; 50: nel; 51: >>; )json"
    R"json(60: nal; 61: >>; 70: nel; 71: >>; 80: nal; 81: >>; 90: nel; 91: >>; )json"
    R"json(100: >%%val-100>; 1000: >%%val-1000>; 1000000: >%%val-1000000>; 1000000000: >%%val-1000000000>;",
            "%%val-100": "0: zal; 1: =%val=;",
            "%%val-1000": "0: rel; 1: =%val=;",
            "%%val-1000000": "0: val; 1: =%val=;",
            "%%val-1000000000": "0: dal; 1: =%val=;"
        },
        "messages": {
            "0001": "Ellenséges {unit_nom} radarhatótávolságon belül.",
            "0005": "{team_named, select, yes {{team} csapata} other {{team_art_cap} {team_nom}}} )json"
    R"json(kilépett a játékból.",
            "0007": "",
            "0013": "{turn_az} {turn}. / {turn}-{turn_ban} / {turn}-{turn_val}",
            "0014": "{turn_az_cap} {turn}. kör kezdődik."
        },
        "nouns": {"red_team": {"name": "Vörös csapat", "forms": {"nom": "vörös csapat", "art": "a"}}}
    },
    "unit": {
        "SUBMARNE": {"name": "Tengeralattjáró", "forms": {"nom": "tengeralattjáró"}}
    }})json";

/* The rule sets give a number the endings of the locative and the accusative. */
static constexpr const char* MessagesTest_Turkish =
    R"json({
    "language": {
        "numberRules": {
            "%loc": "-x: >>; 0: ’da; 1: ’de; 2: ’de; 3: ’te; 4: ’te; 5: ’te; 6: ’da; 7: ’de; 8: ’de; 9: ’da; )json"
    R"json(10: ’da; 11: >>; 20: ’de; 21: >>; 30: ’da; 31: >>; 40: ’ta; 41: >>; 50: ’de; 51: >>; )json"
    R"json(60: ’ta; 61: >>; 70: ’te; 71: >>; 80: ’de; 81: >>; 90: ’da; 91: >>; )json"
    R"json(100: >%%loc-100>; 1000: >%%loc-1000>; 1000000: >%%loc-1000000>; 1000000000: >%%loc-1000000000>;",
            "%%loc-100": "0: ’de; 1: =%loc=;",
            "%%loc-1000": "0: ’de; 1: =%loc=;",
            "%%loc-1000000": "0: ’da; 1: =%loc=;",
            "%%loc-1000000000": "0: ’da; 1: =%loc=;",
            "%acc": "-x: >>; 0: ’ı; 1: ’i; 2: ’yi; 3: ’ü; 4: ’ü; 5: ’i; 6: ’yı; 7: ’yi; 8: ’i; 9: ’u; )json"
    R"json(10: ’u; 11: >>; 20: ’yi; 21: >>; 30: ’u; 31: >>; 40: ’ı; 41: >>; 50: ’yi; 51: >>; )json"
    R"json(60: ’ı; 61: >>; 70: ’i; 71: >>; 80: ’i; 81: >>; 90: ’ı; 91: >>; )json"
    R"json(100: >%%acc-100>; 1000: >%%acc-1000>; 1000000: >%%acc-1000000>; 1000000000: >%%acc-1000000000>;",
            "%%acc-100": "0: ’ü; 1: =%acc=;",
            "%%acc-1000": "0: ’i; 1: =%acc=;",
            "%%acc-1000000": "0: ’u; 1: =%acc=;",
            "%%acc-1000000000": "0: ’ı; 1: =%acc=;"
        },
        "messages": {
            "0009": "{unit_named, select, yes {{unit} adlı {unit_nom}} other {{unit_nom_cap} {unit_serial}}} )json"
    R"json(hazır.",
            "000a": "{units_cap} hazır.",
            "000b": "{unit_nom}",
            "0013": "{turn}{turn_loc} / {turn}{turn_acc}",
            "0015": "Kompleks {complex}{complex_loc}ki fabrikalar yeniden çalıştırıldı.",
            "0016": "Düşman, {unit_named, select, yes {{unit} adlı {unit_acc}} )json"
    R"json(other {{unit_nom_cap} {unit_serial}{unit_serial_acc}}} ele geçirdi."
        }
    },
    "unit": {
        "ENGINEER": {"name": "İstihkam aracı", "forms": {"nom": "istihkam aracı"}},
        "TANK": {"name": "Tank", "forms": {"nom": "tank", "acc": "tankı"}}
    }})json";

static constexpr const char* MessagesTest_French = R"json({
    "language": {
        "messages": {
            "000a": "{units_cap} sont {units_gender, select, feminine {prêtes} other {prêts}}.",
            "000b": "{unit_indef}",
            "000c": "{units_count} {units_gender}"
        }
    },
    "unit": {
        "CORVETTE": {"gender": "feminine", "name": "Corvette", "forms": {"indef": "une corvette"}},
        "FASTBOAT": {"gender": "feminine", "name": "Vedette", "forms": {"indef": "une vedette"}},
        "TANK": {"gender": "masculine", "name": "Char", "forms": {"indef": "un char"}}
    }})json";

static Rpk::Part MessagesTest_MakePart(const std::string& name, const std::string& text) {
    return {name, std::vector<uint8_t>(text.begin(), text.end())};
}

/* A text resource of the languages, English first and the fallback of all the others. */
static std::vector<uint8_t> MessagesTest_MakeResource(const std::vector<std::pair<std::string, std::string>>& texts) {
    std::string index;
    std::vector<Rpk::Part> parts;
    std::vector<uint8_t> resource;
    std::string error;

    for (const auto& [tag, text] : texts) {
        index += index.empty() ? R"json([{"tag": "en_us", "name": "en_us", "complete": true})json"
                               : R"json(, {"tag": ")json" + tag + R"json(", "name": ")json" + tag +
                                     R"json(", "fallback": "en_us", "complete": true})json";
        parts.push_back(MessagesTest_MakePart(tag, text));
    }

    parts.insert(parts.begin(), MessagesTest_MakePart("index", index + "]"));

    EXPECT_TRUE(Rpk::PackParts(parts, resource, error)) << error;

    return resource;
}

/* The player named every team but the first one. */
static MessageTeam MessagesTest_GetTeam(const int64_t team) {
    return (team == 0) ? MessageTeam{"", "red_team", "red_team"} : MessageTeam{"Bordeaux", "", "green_team"};
}

static void SDLCALL MessagesTest_CountLog(void* const count, int, SDL_LogPriority, const char*) {
    ++*static_cast<int32_t*>(count);
}

class MessagesTest : public ::testing::Test {
protected:
    void SetUp() override {
        ASSERT_TRUE(languages.LoadIndex(resource));

        SetLanguage("en_us");
    }

    void TearDown() override { ASSERT_TRUE(TestMain_SetIcuLanguage("en_us")); }

    void SetLanguage(const std::string& tag) {
        languages.ReleaseFormatter();

        ASSERT_TRUE(TestMain_SetIcuLanguage(tag));
        ASSERT_TRUE(languages.SetLanguage(tag, resource));
    }

    /* The number of faults that the log gets with a message. */
    int32_t CountFaults(const Message& message) {
        SDL_LogOutputFunction function;
        void* userdata;
        int32_t count = 0;

        SDL_GetLogOutputFunction(&function, &userdata);
        SDL_SetLogOutputFunction(MessagesTest_CountLog, &count);

        EXPECT_FALSE(languages.Format(message).empty());

        SDL_SetLogOutputFunction(function, userdata);

        return count;
    }

    std::vector<std::string> FormatAll(const std::vector<Message>& messages) {
        std::vector<std::string> result;

        for (const Message& message : messages) {
            result.push_back(languages.Format(message));
        }

        return result;
    }

    /* A file for the running test alone, as tests run side by side. */
    static std::string GetFilePath() {
        return testing::TempDir() + testing::UnitTest::GetInstance()->current_test_info()->name() + ".dat";
    }

    static Message MakeCount(const uint32_t key, const std::string& unit, const int64_t count) {
        return Message(key).AddInteger("count", count).AddNoun("unit", unit);
    }

    static Message MakeReport(const std::vector<Message>& units, const int64_t total) {
        return Message(MESSAGE_REPORT).AddIndex("turn", 1012).AddList("units", units).AddInteger("total", total);
    }

    const std::vector<uint8_t> resource = MessagesTest_MakeResource({{"en_us", MessagesTest_English},
                                                                     {"en_gb", MessagesTest_British},
                                                                     {"de_de", MessagesTest_German},
                                                                     {"ru_ru", MessagesTest_Russian},
                                                                     {"pl_pl", MessagesTest_Polish},
                                                                     {"hu_hu", MessagesTest_Hungarian},
                                                                     {"tr_tr", MessagesTest_Turkish},
                                                                     {"fr_fr", MessagesTest_French}});
    Languages languages{MessagesTest_GetTeam};
};

TEST_F(MessagesTest, ShowsWhatTheArgumentsHold) {
    const Message reaction = Message(MESSAGE_REACTION)
                                 .AddUnit("unit", {"TANK", 5, 2, ""})
                                 .AddPoint("place", {16, 22})
                                 .AddUnit("enemy", {"CORVETTE", 1012, 1, "Bismarck"})
                                 .AddPoint("target", {0, 111});
    const Message upgrade = Message(MESSAGE_UPGRADE).AddUnit("unit", {"TANK", 1012, 14, ""}).AddInteger("amount", 1250);

    EXPECT_EQ(languages.Format(reaction), "Tank 5 at [17,23] reacting to enemy Bismarck at [1,112].");
    EXPECT_EQ(languages.Format(upgrade), "Tank 1012 upgraded to mark XIV for 1,250 raw material.");
    EXPECT_EQ(languages.Format(Message(MESSAGE_CONTACT).AddNoun("unit", "TANK")), "Enemy Tank in radar range.");
    EXPECT_EQ(languages.Format(Message(MESSAGE_CONTACT).AddText("unit", "{unit} ''")),
              "Enemy {unit} '' in radar range.");
}

/* The name that a player typed for a unit hides its type, which a message can still name. */
TEST_F(MessagesTest, NamesTheTypeOfAUnit) {
    const Message named = Message(MESSAGE_IDENTITY).AddUnit("unit", {"CORVETTE", 12, 1, "Bismarck"});
    const Message unnamed = Message(MESSAGE_IDENTITY).AddUnit("unit", {"CORVETTE", 12, 1, ""});

    EXPECT_EQ(languages.Format(named), "Bismarck is Corvette 12.");
    EXPECT_EQ(languages.Format(unnamed), "Corvette 12 is Corvette 12.");
}

TEST_F(MessagesTest, WritesMarksAsRomanNumerals) {
    static constexpr std::pair<uint16_t, const char*> Marks[] = {
        {1, "I"}, {4, "IV"}, {9, "IX"}, {14, "XIV"}, {49, "XLIX"}, {90, "XC"}, {444, "CDXLIV"}, {1994, "MCMXCIV"}};

    for (const auto& [mark, numeral] : Marks) {
        const Message message =
            Message(MESSAGE_UPGRADE).AddUnit("unit", {"TANK", 1, mark, "T"}).AddInteger("amount", 0);

        EXPECT_EQ(languages.Format(message), std::string("T upgraded to mark ") + numeral + " for 0 raw material.");
    }
}

TEST_F(MessagesTest, AgreesWithTheGender) {
    SetLanguage("de_de");

    EXPECT_EQ(languages.Format(Message(MESSAGE_CONTACT).AddNoun("unit", "TANK")),
              "Feindlicher Panzer in Radarreichweite gesichtet.");
    EXPECT_EQ(languages.Format(Message(MESSAGE_CONTACT).AddUnit("unit", {"CORVETTE", 5, 1, "Emden"})),
              "Feindliche Korvette in Radarreichweite gesichtet.");
    EXPECT_EQ(languages.Format(Message(MESSAGE_CONTACT).AddNoun("unit", "SUBMARNE")),
              "Feindliches U-Boot in Radarreichweite gesichtet.");

    SetLanguage("ru_ru");

    EXPECT_EQ(languages.Format(Message(MESSAGE_CONTACT).AddNoun("unit", "TANK")),
              "Обнаружен вражеский танк в зоне действия радара.");
    EXPECT_EQ(languages.Format(Message(MESSAGE_CONTACT).AddNoun("unit", "SUBMARNE")),
              "Обнаружена вражеская подводная лодка в зоне действия радара.");
}

TEST_F(MessagesTest, CountsAsTheLanguageDoes) {
    static constexpr std::pair<int64_t, const char*> Places[] = {{1, "1st"},   {2, "2nd"},   {3, "3rd"},    {4, "4th"},
                                                                 {11, "11th"}, {21, "21st"}, {112, "112th"}};
    static constexpr std::pair<int64_t, const char*> Tanks[] = {{1, "новый танк"},         {2, "2 новых танка"},
                                                                {5, "5 новых танков"},     {21, "21 новый танк"},
                                                                {111, "111 новых танков"}, {104, "104 новых танка"}};
    static constexpr std::pair<int64_t, const char*> Submarines[] = {{1, "новая подводная лодка"},
                                                                     {3, "3 новые подводные лодки"},
                                                                     {12, "12 новых подводных лодок"},
                                                                     {101, "101 новая подводная лодка"}};
    static constexpr std::pair<int64_t, const char*> Turns[] = {
        {0, "0 tur"},   {1, "1 tura"},   {2, "2 tury"},    {5, "5 tur"},       {12, "12 tur"},
        {21, "21 tur"}, {22, "22 tury"}, {112, "112 tur"}, {1200, "1200 tur"}, {12000, "12\302\240000 tur"}};

    for (const auto& [place, text] : Places) {
        EXPECT_EQ(languages.Format(Message(MESSAGE_PLACE).AddInteger("place", place)), std::string(text) + " place");
    }

    EXPECT_EQ(languages.Format(Message(MESSAGE_TURNS).AddInteger("count", 1)), "1 turn");
    EXPECT_EQ(languages.Format(Message(MESSAGE_TURNS).AddInteger("count", 0)), "0 turns");
    EXPECT_EQ(languages.Format(Message(MESSAGE_TURNS).AddInteger("count", 1200)), "1,200 turns");

    SetLanguage("ru_ru");

    for (const auto& [count, text] : Tanks) {
        EXPECT_EQ(languages.Format(MakeCount(MESSAGE_NEW_UNITS, "TANK", count)), text);
    }

    for (const auto& [count, text] : Submarines) {
        EXPECT_EQ(languages.Format(MakeCount(MESSAGE_NEW_UNITS, "SUBMARNE", count)), text);
    }

    SetLanguage("pl_pl");

    for (const auto& [count, text] : Turns) {
        EXPECT_EQ(languages.Format(Message(MESSAGE_TURNS).AddInteger("count", count)), text);
    }
}

/* The number sign shows the number of the plural around it, less the offset of that plural. */
TEST_F(MessagesTest, NumberSignsShowTheirNumber) {
    static constexpr struct {
        int64_t days;
        int64_t units;
        const char* text;
    } Numbers[] = {{1, 5, "1 day"}, {12, 1, "'1' unit in 12 days"}, {1200, 34000, "34,000 units in 1,200 days"}};

    for (const auto& number : Numbers) {
        const Message message =
            Message(MESSAGE_TWO_NUMBERS).AddInteger("days", number.days).AddInteger("units", number.units);

        EXPECT_EQ(languages.Format(message), number.text);
    }

    EXPECT_EQ(languages.Format(Message(MESSAGE_OTHERS).AddInteger("count", 1)), "you");
    EXPECT_EQ(languages.Format(Message(MESSAGE_OTHERS).AddInteger("count", 2)), "you and 1 other of 2");
    EXPECT_EQ(languages.Format(Message(MESSAGE_OTHERS).AddInteger("count", 1201)), "you and 1,200 others");
}

/* The ending of a number follows the last word that a speaker says, the article before it the first one. */
TEST_F(MessagesTest, EndingsFollowTheSoundOfTheNumber) {
    static constexpr struct {
        int64_t number;
        const char* hungarian;
        const char* turkish;
    } Numbers[] = {{1, "az 1. / 1-ben / 1-gyel", "1’de / 1’i"},
                   {5, "az 5. / 5-ben / 5-tel", "5’te / 5’i"},
                   {6, "a 6. / 6-ban / 6-tal", "6’da / 6’yı"},
                   {40, "a 40. / 40-ben / 40-nel", "40’ta / 40’ı"},
                   {53, "az 53. / 53-ban / 53-mal", "53’te / 53’ü"},
                   {100, "a 100. / 100-ban / 100-zal", "100’de / 100’ü"},
                   {1000, "az 1000. / 1000-ben / 1000-rel", "1000’de / 1000’i"},
                   {2001, "a 2001. / 2001-ben / 2001-gyel", "2001’de / 2001’i"},
                   {1000000, "az 1000000. / 1000000-ban / 1000000-val", "1000000’da / 1000000’u"},
                   {-5, "a -5. / -5-ben / -5-tel", "-5’te / -5’i"}};

    SetLanguage("hu_hu");

    for (const auto& number : Numbers) {
        EXPECT_EQ(languages.Format(Message(MESSAGE_ENDINGS).AddIndex("turn", number.number)), number.hungarian);
    }

    EXPECT_EQ(languages.Format(Message(MESSAGE_TURN_BEGINS).AddIndex("turn", 5)), "Az 5. kör kezdődik.");
    EXPECT_EQ(languages.Format(Message(MESSAGE_TURN_BEGINS).AddIndex("turn", 6)), "A 6. kör kezdődik.");

    SetLanguage("tr_tr");

    for (const auto& number : Numbers) {
        EXPECT_EQ(languages.Format(Message(MESSAGE_ENDINGS).AddIndex("turn", number.number)), number.turkish);
    }

    EXPECT_EQ(languages.Format(Message(MESSAGE_ENDINGS).AddInteger("turn", 40)), "40’ta / 40’ı");
    EXPECT_EQ(languages.Format(Message(MESSAGE_RESTARTED).AddIndex("complex", 5)),
              "Kompleks 5’teki fabrikalar yeniden çalıştırıldı.");
    EXPECT_EQ(languages.Format(Message(MESSAGE_RESTARTED).AddIndex("complex", 6)),
              "Kompleks 6’daki fabrikalar yeniden çalıştırıldı.");
}

/* No ending follows a typed name, as nobody knows how it sounds. */
TEST_F(MessagesTest, SerialNumbersHaveEndings) {
    SetLanguage("tr_tr");

    EXPECT_EQ(languages.Format(Message(MESSAGE_CAPTURED).AddUnit("unit", {"TANK", 5, 1, ""})),
              "Düşman, Tank 5’i ele geçirdi.");
    EXPECT_EQ(languages.Format(Message(MESSAGE_CAPTURED).AddUnit("unit", {"TANK", 1206, 1, ""})),
              "Düşman, Tank 1206’yı ele geçirdi.");
    EXPECT_EQ(languages.Format(Message(MESSAGE_CAPTURED).AddUnit("unit", {"TANK", 5, 1, "Bordeaux"})),
              "Düşman, Bordeaux adlı tankı ele geçirdi.");
}

TEST_F(MessagesTest, RuleSetsFallBack) {
    EXPECT_EQ(languages.Format(Message(MESSAGE_QUEUE).AddInteger("count", 8)), "Waiting in an 8 turn queue.");
    EXPECT_EQ(languages.Format(Message(MESSAGE_QUEUE).AddInteger("count", 11000)), "Waiting in an 11,000 turn queue.");

    SetLanguage("en_gb");

    EXPECT_EQ(languages.Format(Message(MESSAGE_QUEUE).AddInteger("count", 8)), "An 8 turn queue.");
    EXPECT_EQ(languages.Format(Message(MESSAGE_QUEUE).AddInteger("count", 10)), "A 10 turn queue.");
}

/* A variant of a language needs patterns of its own only where the words around the names differ. */
TEST_F(MessagesTest, VariantsShareTheirPatterns) {
    const Message scout = Message(MESSAGE_CONTACT).AddUnit("unit", {"SCOUT", 5, 1, ""});
    const Message units = Message(MESSAGE_ALL_READY)
                              .AddList("units", {Message(MESSAGE_A_UNIT).AddNoun("unit", "TANK"),
                                                 Message(MESSAGE_A_UNIT).AddNoun("unit", "CORVETTE"),
                                                 Message(MESSAGE_A_UNIT).AddNoun("unit", "SCOUT")});
    const Message team = Message(MESSAGE_COLOR).AddTeam("team", 1);
    const Message place = Message(MESSAGE_PLACE).AddInteger("place", 2);

    EXPECT_EQ(FormatAll({scout, MakeCount(MESSAGE_NEW_UNITS, "SCOUT", 3), units, team, place}),
              (std::vector<std::string>{"Enemy Scout 5 in radar range.", "3 new scouts",
                                        "A tank, a corvette, and a scout are ready.", "Bordeaux is the Green Team.",
                                        "2nd place"}));

    SetLanguage("en_gb");

    EXPECT_EQ(FormatAll({scout, MakeCount(MESSAGE_NEW_UNITS, "SCOUT", 3), units, team, place}),
              (std::vector<std::string>{"Enemy Scout Car 5 in radar range.", "3 new scout cars",
                                        "A tank, a corvette and a scout car are ready.",
                                        "Bordeaux is the Emerald Team.", "2nd place"}));
    EXPECT_EQ(CountFaults(scout), 0);
}

TEST_F(MessagesTest, FormatsNumbersBySkeletons) {
    const Message message = Message(MESSAGE_ROUNDED).AddInteger("number", 1234567);

    EXPECT_EQ(languages.Format(message), "1,234,567");

    SetLanguage("de_de");

    EXPECT_EQ(languages.Format(message), "1.234.567");
}

/* A change of nothing has a sign too. */
TEST_F(MessagesTest, NumbersCanShowTheirSign) {
    static constexpr std::pair<int64_t, const char*> Changes[] = {
        {3, "16 (+3 / turn)"}, {0, "16 (+0 / turn)"}, {-21, "16 (-21 / turn)"}, {1250, "16 (+1,250 / turn)"}};

    for (const auto& [change, text] : Changes) {
        const Message message = Message(MESSAGE_CHANGE).AddInteger("total", 16).AddInteger("change", change);

        EXPECT_EQ(languages.Format(message), text);
    }
}

TEST_F(MessagesTest, JoinsLists) {
    const std::vector<Message> units = {MakeCount(MESSAGE_NEW_UNITS, "TANK", 1),
                                        MakeCount(MESSAGE_NEW_UNITS, "CORVETTE", 1),
                                        MakeCount(MESSAGE_NEW_UNITS, "TANK", 3)};

    EXPECT_EQ(languages.Format(MakeReport({units[0]}, 1)), "Begin turn 1012.\nA new tank is available this turn.");
    EXPECT_EQ(languages.Format(MakeReport({units[2]}, 3)), "Begin turn 1012.\n3 new tanks are available this turn.");
    EXPECT_EQ(languages.Format(MakeReport({units[1], units[2]}, 4)),
              "Begin turn 1012.\nA new corvette and 3 new tanks are available this turn.");
    EXPECT_EQ(languages.Format(MakeReport(units, 5)),
              "Begin turn 1012.\nA new tank, a new corvette, and 3 new tanks are available this turn.");

    SetLanguage("de_de");

    EXPECT_EQ(languages.Format(MakeReport(units, 5)),
              "Runde 1012.\nIn dieser Runde sind ein neuer Panzer, eine neue Korvette und 3 neue Panzer verfügbar.");
}

TEST_F(MessagesTest, AReportHasALineForEachMessage) {
    const Message contact = Message(MESSAGE_CONTACT).AddNoun("unit", "TANK");
    const Message turns = Message(MESSAGE_TURNS).AddInteger("count", 1200);
    const Message report(std::vector<Message>{contact, turns, Message("x")});

    EXPECT_EQ(languages.Format(report), "Enemy Tank in radar range.\n1,200 turns\nx");
    EXPECT_EQ(languages.Format(Message(std::vector<Message>{contact})), "Enemy Tank in radar range.");
    EXPECT_EQ(languages.Format(Message(std::vector<Message>{})), "");

    /* A line that the language lacks comes from its fallback alone. */
    SetLanguage("de_de");

    EXPECT_EQ(languages.Format(report), "Feindlicher Panzer in Radarreichweite gesichtet.\n1,200 turns\nx");
}

TEST_F(MessagesTest, ListsHaveACountAndAGender) {
    const Message corvette = Message(MESSAGE_A_UNIT).AddNoun("unit", "CORVETTE");
    const Message boat = Message(MESSAGE_A_UNIT).AddIndex("turn", 1).AddUnit("unit", {"FASTBOAT", 1, 1, ""});
    const Message submarine = Message(MESSAGE_A_UNIT).AddNoun("unit", "SUBMARNE");
    const Message tank = Message(MESSAGE_A_UNIT).AddNoun("unit", "TANK");
    const Message text = Message(MESSAGE_A_UNIT).AddText("unit", "x");

    EXPECT_EQ(languages.Format(Message(MESSAGE_LIST_FACTS).AddList("units", {corvette, tank})), "2 other");
    EXPECT_EQ(languages.Format(Message(MESSAGE_LIST_FACTS).AddList("units", {})), "0 other");
    EXPECT_EQ(languages.Format(Message(MESSAGE_LIST_FACTS).AddList("units", {text})), "1 other");

    SetLanguage("fr_fr");

    EXPECT_EQ(languages.Format(Message(MESSAGE_ALL_READY).AddList("units", {corvette, boat})),
              "Une corvette et une vedette sont prêtes.");
    EXPECT_EQ(languages.Format(Message(MESSAGE_ALL_READY).AddList("units", {corvette, tank})),
              "Une corvette et un char sont prêts.");
    EXPECT_EQ(languages.Format(Message(MESSAGE_LIST_FACTS).AddList("units", {boat})), "1 feminine");

    SetLanguage("de_de");

    EXPECT_EQ(languages.Format(Message(MESSAGE_LIST_FACTS).AddList("units", {submarine})), "1 neuter");
    EXPECT_EQ(languages.Format(Message(MESSAGE_LIST_FACTS).AddList("units", {corvette, corvette})), "2 other");
}

TEST_F(MessagesTest, NamesTeams) {
    EXPECT_EQ(languages.Format(Message(MESSAGE_TEAM_LEFT).AddTeam("team", 0)), "Red Team has left the game.");
    EXPECT_EQ(languages.Format(Message(MESSAGE_TEAM_LEFT).AddTeam("team", 1)), "Bordeaux has left the game.");

    SetLanguage("hu_hu");

    EXPECT_EQ(languages.Format(Message(MESSAGE_TEAM_LEFT).AddTeam("team", 0)), "A vörös csapat kilépett a játékból.");
    EXPECT_EQ(languages.Format(Message(MESSAGE_TEAM_LEFT).AddTeam("team", 1)), "Bordeaux csapata kilépett a játékból.");
}

/* The Hungarian pattern has the forms of a default name too, which the pattern does not show for a typed name. */
/* The name that a player typed for a team hides its color, which a message can still name. */
TEST_F(MessagesTest, NamesTeamsByTheirColors) {
    EXPECT_EQ(languages.Format(Message(MESSAGE_COLOR).AddTeam("team", 0)), "Red Team is the Red Team.");
    EXPECT_EQ(languages.Format(Message(MESSAGE_COLOR).AddTeam("team", 1)), "Bordeaux is the Green Team.");

    SetLanguage("ru_ru");

    EXPECT_EQ(languages.Format(Message(MESSAGE_COLOR).AddTeam("team", 1)), "Из игры вышла зеленая команда.");
}

TEST_F(MessagesTest, ATypedTeamNameNeedsNoNoun) {
    SetLanguage("hu_hu");

    EXPECT_EQ(CountFaults(Message(MESSAGE_TEAM_LEFT).AddTeam("team", 1)), 0);
}

TEST_F(MessagesTest, CapitalsFollowTheLanguage) {
    const Message named = Message(MESSAGE_READY).AddUnit("unit", {"ENGINEER", 5, 1, "ilyas"});
    const Message unnamed = Message(MESSAGE_READY).AddUnit("unit", {"ENGINEER", 5, 1, ""});
    const std::vector<Message> units = {Message(MESSAGE_A_UNIT).AddNoun("unit", "ENGINEER")};

    EXPECT_EQ(languages.Format(named), "Ilyas is ready.");

    SetLanguage("tr_tr");

    EXPECT_EQ(languages.Format(named), "ilyas adlı istihkam aracı hazır.");
    EXPECT_EQ(languages.Format(unnamed), "İstihkam aracı 5 hazır.");
    EXPECT_EQ(languages.Format(Message(MESSAGE_ALL_READY).AddList("units", units)), "İstihkam aracı hazır.");
}

TEST_F(MessagesTest, AMessageComesFromOneLanguage) {
    SetLanguage("hu_hu");

    EXPECT_EQ(languages.Format(Message(MESSAGE_CONTACT).AddNoun("unit", "SUBMARNE")),
              "Ellenséges tengeralattjáró radarhatótávolságon belül.");
    EXPECT_EQ(languages.Format(MakeReport({MakeCount(MESSAGE_NEW_UNITS, "TANK", 1)}, 1)),
              "Begin turn 1012.\nA new tank is available this turn.");
    EXPECT_EQ(languages.Format(Message(MESSAGE_TURNS).AddInteger("count", 1200)), "1,200 turns");

    /* What the language lacks of a noun shows the name of its fallback, or the ID that no language knows. */
    EXPECT_EQ(languages.Format(Message(MESSAGE_CONTACT).AddNoun("unit", "SCOUT")),
              "Ellenséges Scout radarhatótávolságon belül.");
    EXPECT_EQ(languages.Format(Message(MESSAGE_CONTACT).AddNoun("unit", "LASER")),
              "Ellenséges LASER radarhatótávolságon belül.");
    EXPECT_EQ(languages.Format(Message(MESSAGE_READY).AddUnit("unit", {"SUBMARNE", 7, 1, ""})), "SUBMARNE 7 is ready.");
}

TEST_F(MessagesTest, QuotesAreThoseOfMessageFormat) {
    EXPECT_EQ(languages.Format(Message(MESSAGE_QUOTES).AddText("name", "Max").AddIndex("turn", 7)),
              "It's Max's turn: {7}");
    EXPECT_EQ(languages.Format(Message(MESSAGE_KEY_HINT)), "Press {F1}, it's free.");
    EXPECT_EQ(languages.GetMessage(MESSAGE_KEY_HINT), "Press {F1}, it's free.");
    EXPECT_EQ(languages.GetMessage(MESSAGE_CANNOT), "Can't open 'x'");
}

TEST_F(MessagesTest, StaticTextStaysWhereItIs) {
    const char* const text = languages.GetMessage(MESSAGE_KEY_HINT).c_str();

    SetLanguage("de_de");

    EXPECT_EQ(languages.GetMessage(MESSAGE_KEY_HINT).c_str(), text);

    SetLanguage("en_us");

    EXPECT_EQ(languages.GetMessage(MESSAGE_KEY_HINT).c_str(), text);
    EXPECT_STREQ(text, "Press {F1}, it's free.");
}

TEST_F(MessagesTest, AMessageOutlivesAChangeOfTheLanguage) {
    const Message message = MakeReport({MakeCount(MESSAGE_NEW_UNITS, "TANK", 2)}, 2);

    EXPECT_EQ(languages.Format(message), "Begin turn 1012.\n2 new tanks are available this turn.");

    SetLanguage("de_de");

    EXPECT_EQ(languages.Format(message), "Runde 1012.\nIn dieser Runde sind 2 neue Panzer verfügbar.");

    SetLanguage("en_us");

    EXPECT_EQ(languages.Format(message), "Begin turn 1012.\n2 new tanks are available this turn.");
}

TEST_F(MessagesTest, TextStaysAsItIs) {
    const Message text("Team: it''s {x}, {count, plural, other {#}}\n");
    const std::vector<Message> names = {Message("ilyas"), Message("Bordeaux")};

    EXPECT_EQ(languages.Format(text), "Team: it''s {x}, {count, plural, other {#}}\n");
    EXPECT_EQ(languages.Format(Message("")), "");
    EXPECT_EQ(languages.Format(Message(MESSAGE_ALL_READY).AddList("units", names)), "Ilyas and Bordeaux are ready.");

    SetLanguage("tr_tr");

    EXPECT_EQ(languages.Format(text), "Team: it''s {x}, {count, plural, other {#}}\n");
    EXPECT_EQ(languages.Format(Message(MESSAGE_ALL_READY).AddList("units", names)), "İlyas ve Bordeaux hazır.");
}

TEST_F(MessagesTest, SavesKeepMessages) {
    const std::vector<Message> messages = {
        Message(MESSAGE_REACTION)
            .AddUnit("unit", {"TANK", 1012, 14, ""})
            .AddPoint("place", {16, 22})
            .AddUnit("enemy", {"CORVETTE", 1, 1, "Şükrü"})
            .AddPoint("target", {-1, 32766}),
        Message(MESSAGE_UPGRADE).AddUnit("unit", {"TANK", UINT16_MAX, 14, ""}).AddInteger("amount", INT64_MIN),
        MakeReport({MakeCount(MESSAGE_NEW_UNITS, "TANK", 1), MakeCount(MESSAGE_NEW_UNITS, "CORVETTE", 2)}, 3),
        Message(MESSAGE_CONTACT).AddNoun("unit", "SUBMARNE"),
        Message(MESSAGE_TEAM_LEFT).AddTeam("team", 0),
        Message(MESSAGE_TEAM_LEFT).AddTeam("team", 1),
        Message(MESSAGE_QUOTES).AddText("name", "{x}\n''").AddIndex("turn", -7),
        Message("Bordeaux: it''s {x}"),
        Message(std::vector<Message>{Message(MESSAGE_KEY_HINT), Message(MESSAGE_CONTACT).AddNoun("unit", "TANK")}),
        Message(MESSAGE_KEY_HINT)};
    const std::vector<std::string> english = FormatAll(messages);
    std::vector<Message> loaded;
    SmartFileWriter writer(GetFilePath());
    SmartFileReader reader;
    uint16_t format{0};
    uint8_t byte{0};

    writer.Write(SmartFileFormat::LATEST);

    for (const Message& message : messages) {
        message.FileSave(writer);
    }

    ASSERT_TRUE(writer.Close());
    ASSERT_TRUE(reader.Open(GetFilePath()));
    ASSERT_TRUE(reader.Read(format));

    for (size_t i = 0; i < messages.size(); ++i) {
        loaded.emplace_back(reader);
    }

    EXPECT_FALSE(reader.Read(byte));
    EXPECT_TRUE(reader.Close());

    EXPECT_EQ(english[0], "Tank 1012 at [17,23] reacting to enemy Şükrü at [0,32767].");
    EXPECT_EQ(english[7], "Bordeaux: it''s {x}");
    EXPECT_EQ(FormatAll(loaded), english);

    SetLanguage("de_de");

    EXPECT_EQ(FormatAll(loaded), FormatAll(messages));
    EXPECT_EQ(languages.Format(loaded[2]),
              "Runde 1012.\nIn dieser Runde sind ein neuer Panzer und 2 neue Korvetten verfügbar.");
    EXPECT_EQ(languages.Format(loaded[7]), "Bordeaux: it''s {x}");

    std::remove(GetFilePath().c_str());
}

TEST_F(MessagesTest, OldSavesHoldTextAlone) {
    static constexpr char Text[] = "Enemy Tank in radar range. It''s {x}";
    SmartFileWriter writer(GetFilePath());
    SmartFileReader reader;
    uint16_t number{0};

    writer.Write(SmartFileFormat::V70);
    writer.Write(static_cast<uint16_t>(sizeof(Text)));
    writer.Write(Text, sizeof(Text));
    writer.Write(static_cast<uint16_t>(0x1234));

    ASSERT_TRUE(writer.Close());
    ASSERT_TRUE(reader.Open(GetFilePath()));
    ASSERT_TRUE(reader.Read(number));

    const Message message(reader);

    ASSERT_TRUE(reader.Read(number));
    EXPECT_EQ(number, 0x1234);
    EXPECT_TRUE(reader.Close());

    SetLanguage("de_de");

    EXPECT_EQ(languages.Format(message), Text);

    std::remove(GetFilePath().c_str());
}

TEST_F(MessagesTest, NamesWhatItCannotFormat) {
    const Message broken = Message(MESSAGE_BROKEN).AddInteger("count", 1);
    const Message no_argument = Message(MESSAGE_CONTACT).AddNoun("units", "TANK");
    const Message wrong_form = Message(MESSAGE_WRONG_FORM).AddText("name", "x");
    const Message wrong_capital = Message(MESSAGE_WRONG_CAPITAL).AddInteger("count", 1);
    const Message wrong_plural = Message(MESSAGE_WRONG_PLURAL).AddText("name", "x");
    const Message wrong_field = Message(MESSAGE_WRONG_FIELD).AddNoun("noun", "TANK").AddText("name", "x");
    const Message numbered = Message(MESSAGE_NUMBERED).AddText("name", "x");
    const Message wrong_rule = Message(MESSAGE_WRONG_RULE).AddIndex("turn", 5);

    EXPECT_EQ(languages.Format(broken), "<format error 0020>");
    EXPECT_EQ(languages.Format(no_argument), "<format error 0001>");
    EXPECT_EQ(languages.Format(wrong_form), "<format error 0021>");
    EXPECT_EQ(languages.Format(wrong_capital), "<format error 0022>");
    EXPECT_EQ(languages.Format(wrong_plural), "<format error 0023>");
    EXPECT_EQ(languages.Format(wrong_field), "<format error 0024>");
    EXPECT_EQ(languages.Format(numbered), "<format error 0025>");
    EXPECT_EQ(languages.Format(wrong_rule), "<format error 0026>");
    EXPECT_EQ(languages.Format(Message(0x12ab)), "<missing string 12ab>");
    EXPECT_EQ(languages.GetMessage(MESSAGE_CONTACT), "<format error 0001>");
    EXPECT_EQ(languages.Format(Message(MESSAGE_ALL_READY).AddList("units", {broken, Message(0x12ab)})),
              "<format error 0020> and <format error 12ab> are ready.");
}

TEST_F(MessagesTest, LogsAFaultOnce) {
    const Message no_argument(MESSAGE_CONTACT);
    const Message no_noun = Message(MESSAGE_CONTACT).AddNoun("unit", "LASER");

    EXPECT_EQ(CountFaults(no_argument), 1);
    EXPECT_EQ(CountFaults(no_argument), 0);
    EXPECT_EQ(languages.Format(no_argument), "<format error 0001>");

    EXPECT_EQ(CountFaults(no_noun), 1);
    EXPECT_EQ(CountFaults(no_noun), 0);
    EXPECT_EQ(languages.Format(no_noun), "Enemy LASER in radar range.");
}

/* A letter is one unit wide. */
static int32_t MessagesTest_GetWidth(const char* const text) { return static_cast<int32_t>(SDL_utf8strlen(text)); }

/* A number in the most exact form that fits, or else in the narrowest one. A field too narrow for every form of the
 * language gets a short form of the fallback. */
TEST_F(MessagesTest, NumbersFitTheirField) {
    static const struct {
        const char* tag;
        int64_t number;
        int32_t width;
        const char* text;
    } Numbers[] = {{"en_us", 0, 1, "0"},
                   {"en_us", 999, 1, "999"},
                   {"en_us", 1000, 5, "1,000"},
                   {"en_us", 1000, 4, "1K"},
                   {"en_us", 1234, 5, "1,234"},
                   {"en_us", 1234, 4, "1.2K"},
                   {"en_us", 1234, 3, "1K"},
                   {"en_us", 1234, 1, "1K"},
                   {"en_us", 1750, 2, "2K"},
                   {"en_us", 12345, 5, "12K"},
                   {"en_us", 123456, 7, "123,456"},
                   {"en_us", 123456, 6, "123K"},
                   {"en_us", 1234567, 8, "1.2M"},
                   {"en_us", 1234567, 2, "1M"},
                   {"en_us", -1234, 5, "-1.2K"},
                   {"de_de", 1234, 5, "1.234"},
                   {"de_de", 1234, 4, "1234"},
                   {"de_de", 1234, 3, "1K"},
                   {"de_de", 1234567, 8, "1,2\302\240Mio."},
                   {"de_de", 1234567, 6, "1\302\240Mio."},
                   {"de_de", 1234567, 5, "1.2M"},
                   {"ru_ru", 1234, 5, "1\302\240234"},
                   {"ru_ru", 1234, 4, "1.2K"},
                   {"ru_ru", 123456, 3, "123K"},
                   {"hu_hu", 1234, 4, "1234"},
                   {"hu_hu", 1234, 3, "1\302\240E"},
                   {"hu_hu", 1234, 1, "1K"}};

    for (const auto& number : Numbers) {
        SetLanguage(number.tag);

        EXPECT_EQ(languages.FormatNumber(number.number, number.width, MessagesTest_GetWidth), number.text)
            << number.tag << " " << number.number << " " << number.width;
    }
}

/* All numbers are grouped by the rules of the language, whether or not ICU formats the rest of the message. */
TEST(MessagesIcuTest, NumbersLookAsTheLanguageWritesThem) {
    static constexpr int64_t Numbers[] = {0, 1, 10, 999, 1000, 9999, 10000, 1234567, -1, -1000, INT64_MAX, INT64_MIN};
    std::vector<std::pair<std::string, std::string>> texts;

    for (const char* const tag : Rpk::LanguageTags) {
        texts.emplace_back(tag, R"json({"language": {"messages": {"0007": "{count, plural, other {{count} / #}}", )json"
                                R"json("000d": "{number}"}}})json");
    }

    const std::vector<uint8_t> resource = MessagesTest_MakeResource(texts);
    Languages languages;

    ASSERT_TRUE(languages.LoadIndex(resource));

    for (const char* const tag : Rpk::LanguageTags) {
        languages.ReleaseFormatter();

        ASSERT_TRUE(TestMain_SetIcuLanguage(tag));
        ASSERT_TRUE(languages.SetLanguage(tag, resource));

        for (const int64_t number : Numbers) {
            const icu::UnicodeString name(u"number");
            const icu::UnicodeString pattern(u"{number, number, ::precision-integer}");
            const icu::Formattable argument(number);
            icu::UnicodeString expected;
            std::string text;
            UErrorCode status = U_ZERO_ERROR;

            icu::MessageFormat(pattern, icu::Locale(tag), status).format(&name, &argument, 1, expected, status);
            expected.toUTF8String(text);

            ASSERT_TRUE(U_SUCCESS(status)) << tag;
            EXPECT_EQ(languages.Format(Message(MESSAGE_AMOUNT).AddInteger("number", number)), text) << tag;
            EXPECT_EQ(languages.Format(Message(MESSAGE_TURNS).AddInteger("count", number)), text + " / " + text) << tag;
        }
    }

    languages.ReleaseFormatter();

    EXPECT_TRUE(TestMain_SetIcuLanguage("en_us"));
}
