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
    MESSAGE_QUOTES = 0x0010,
    MESSAGE_KEY_HINT = 0x0011,
    MESSAGE_CANNOT = 0x0012,
    MESSAGE_BROKEN = 0x0020,
    MESSAGE_WRONG_FORM = 0x0021,
    MESSAGE_WRONG_CAPITAL = 0x0022,
    MESSAGE_WRONG_PLURAL = 0x0023,
    MESSAGE_WRONG_FIELD = 0x0024,
    MESSAGE_NUMBERED = 0x0025,
};

static constexpr const char* MessagesTest_English = R"json({
    "language": {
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
            "0010": "It''s {name}'s turn: '{'{turn}'}'",
            "0011": "Press '{F1}', it''s free.",
            "0012": "Can't open 'x'",
            "0020": "{count, plural, one {broken}",
            "0021": "{name_acc}",
            "0022": "{count_cap}",
            "0023": "{name, plural, other {#}}",
            "0024": "{noun_gender} {name_gender}",
            "0025": "{0}",
            "1ed9": "{name} {serial}"
        },
        "nouns": {"team_red": {"name": "Red Team"}}
    },
    "unit": {
        "CORVETTE": {"name": "Corvette", "forms": {"one": "corvette", "other": "corvettes"}},
        "SCOUT": {"name": "Scout", "forms": {"one": "scout", "other": "scouts"}},
        "TANK": {"name": "Tank", "forms": {"one": "tank", "other": "tanks"}}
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
    R"json(many {# новых {unit_count_many}} other {# новых {unit_count_few}}}"
        }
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

static constexpr const char* MessagesTest_Hungarian = R"json({
    "language": {
        "messages": {
            "0001": "Ellenséges {unit_nom} radarhatótávolságon belül.",
            "0005": "{team_named, select, yes {{team} csapata} other {{team_art_cap} {team_nom}}} )json"
                                                      R"json(kilépett a játékból.",
            "0007": ""
        },
        "nouns": {"team_red": {"name": "Vörös csapat", "forms": {"nom": "vörös csapat", "art": "a"}}}
    },
    "unit": {
        "SUBMARNE": {"name": "Tengeralattjáró", "forms": {"nom": "tengeralattjáró"}}
    }})json";

static constexpr const char* MessagesTest_Turkish = R"json({
    "language": {
        "messages": {
            "0009": "{unit_named, select, yes {{unit} adlı {unit_nom}} other {{unit_nom_cap} {unit_serial}}} )json"
                                                    R"json(hazır.",
            "000a": "{units_cap} hazır.",
            "000b": "{unit_nom}"
        }
    },
    "unit": {
        "ENGINEER": {"name": "İstihkam aracı", "forms": {"nom": "istihkam aracı"}}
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
    return (team == 0) ? MessageTeam{"", "team_red"} : MessageTeam{"Bordeaux", ""};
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

    static Message MakeCount(const uint32_t key, const std::string& unit, const int64_t count) {
        return Message(key).AddInteger("count", count).AddNoun("unit", unit);
    }

    static Message MakeReport(const std::vector<Message>& units, const int64_t total) {
        return Message(MESSAGE_REPORT).AddIndex("turn", 1012).AddList("units", units).AddInteger("total", total);
    }

    const std::vector<uint8_t> resource = MessagesTest_MakeResource({{"en_us", MessagesTest_English},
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
    static constexpr std::pair<int64_t, const char*> Turns[] = {{0, "0 tur"},    {1, "1 tura"},   {2, "2 tury"},
                                                                {5, "5 tur"},    {12, "12 tur"},  {21, "21 tur"},
                                                                {22, "22 tury"}, {112, "112 tur"}};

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

TEST_F(MessagesTest, FormatsNumbersBySkeletons) {
    const Message message = Message(MESSAGE_ROUNDED).AddInteger("number", 1234567);

    EXPECT_EQ(languages.Format(message), "1,234,567");

    SetLanguage("de_de");

    EXPECT_EQ(languages.Format(message), "1.234.567");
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

TEST_F(MessagesTest, NamesWhatItCannotFormat) {
    const Message broken = Message(MESSAGE_BROKEN).AddInteger("count", 1);
    const Message no_argument = Message(MESSAGE_CONTACT).AddNoun("units", "TANK");
    const Message wrong_form = Message(MESSAGE_WRONG_FORM).AddText("name", "x");
    const Message wrong_capital = Message(MESSAGE_WRONG_CAPITAL).AddInteger("count", 1);
    const Message wrong_plural = Message(MESSAGE_WRONG_PLURAL).AddText("name", "x");
    const Message wrong_field = Message(MESSAGE_WRONG_FIELD).AddNoun("noun", "TANK").AddText("name", "x");
    const Message numbered = Message(MESSAGE_NUMBERED).AddText("name", "x");

    EXPECT_EQ(languages.Format(broken), "<format error 0020>");
    EXPECT_EQ(languages.Format(no_argument), "<format error 0001>");
    EXPECT_EQ(languages.Format(wrong_form), "<format error 0021>");
    EXPECT_EQ(languages.Format(wrong_capital), "<format error 0022>");
    EXPECT_EQ(languages.Format(wrong_plural), "<format error 0023>");
    EXPECT_EQ(languages.Format(wrong_field), "<format error 0024>");
    EXPECT_EQ(languages.Format(numbered), "<format error 0025>");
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

/* Patterns that only place their arguments are formatted without ICU, and nobody shall see the difference. */
TEST(MessagesIcuTest, NumbersLookAsIcuWritesThem) {
    static constexpr int64_t Numbers[] = {0, 1, 10, 999, 1000, 9999, 10000, 1234567, -1, -1000, INT64_MAX, INT64_MIN};
    std::vector<std::pair<std::string, std::string>> texts;

    for (const char* const tag : Rpk::LanguageTags) {
        texts.emplace_back(tag, R"json({"language": {"messages": {"000d": "{number}"}}})json");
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
            const icu::UnicodeString pattern(u"{number}");
            const icu::Formattable argument(number);
            icu::UnicodeString expected;
            std::string text;
            UErrorCode status = U_ZERO_ERROR;

            icu::MessageFormat(pattern, icu::Locale(tag), status).format(&name, &argument, 1, expected, status);
            expected.toUTF8String(text);

            ASSERT_TRUE(U_SUCCESS(status)) << tag;
            EXPECT_EQ(languages.Format(Message(MESSAGE_AMOUNT).AddInteger("number", number)), text) << tag;
        }
    }

    languages.ReleaseFormatter();

    EXPECT_TRUE(TestMain_SetIcuLanguage("en_us"));
}
