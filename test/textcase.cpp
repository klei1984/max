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

#include "textcase.hpp"

#include <gtest/gtest.h>
#include <unicode/locid.h>

TEST(TextCaseTest, MapsAscii) {
    EXPECT_EQ(TextCase_ToUpper("Mechanized Assault & Exploration", "en_us"), "MECHANIZED ASSAULT & EXPLORATION");
    EXPECT_EQ(TextCase_ToLower("Mechanized Assault & Exploration", "en_us"), "mechanized assault & exploration");
    EXPECT_EQ(TextCase_ToUpper("", "en_us"), "");
    EXPECT_EQ(TextCase_ToLower("", "en_us"), "");

    /* the neighbours of the letters stay */
    EXPECT_EQ(TextCase_ToUpper("@AZ[`az{ 123 _-.", "en_us"), "@AZ[`AZ{ 123 _-.");
    EXPECT_EQ(TextCase_ToLower("@AZ[`az{ 123 _-.", "en_us"), "@az[`az{ 123 _-.");
}

TEST(TextCaseTest, MapsEveryAlphabet) {
    EXPECT_EQ(TextCase_ToUpper("Gépesített Támadás és Felderítés", "hu_hu"), "GÉPESÍTETT TÁMADÁS ÉS FELDERÍTÉS");
    EXPECT_EQ(TextCase_ToLower("GÉPESÍTETT TÁMADÁS ÉS FELDERÍTÉS", "hu_hu"), "gépesített támadás és felderítés");
    EXPECT_EQ(TextCase_ToUpper("Завод воздушной техники", "ru_ru"), "ЗАВОД ВОЗДУШНОЙ ТЕХНИКИ");
    EXPECT_EQ(TextCase_ToLower("ЗАВОД ВОЗДУШНОЙ ТЕХНИКИ", "ru_ru"), "завод воздушной техники");

    /* the last sigma of a word has a form of its own */
    EXPECT_EQ(TextCase_ToLower("ΟΔΟΣ", "el_gr"), "οδος");

    /* one letter becomes two */
    EXPECT_EQ(TextCase_ToUpper("Straße", "de_de"), "STRASSE");
    EXPECT_EQ(TextCase_ToLower("ẞ", "de_de"), "ß");

    EXPECT_EQ(TextCase_ToUpper("ĳsland", "nl_nl"), "ĲSLAND");

    /* an accent on its own stays behind its letter */
    EXPECT_EQ(TextCase_ToUpper("e\u0301", "fr_fr"), "E\u0301");
    EXPECT_EQ(TextCase_ToUpper("\U0001F468\u200D\U0001F469\u200D\U0001F467 ok", "en_us"),
              "\U0001F468\u200D\U0001F469\u200D\U0001F467 OK");
}

TEST(TextCaseTest, FollowsTheLanguage) {
    EXPECT_EQ(TextCase_ToUpper("istanbul", "en_us"), "ISTANBUL");
    EXPECT_EQ(TextCase_ToUpper("istanbul", "tr_tr"), "İSTANBUL");
    EXPECT_EQ(TextCase_ToUpper("ısparta", "tr_tr"), "ISPARTA");
    EXPECT_EQ(TextCase_ToLower("ISPARTA", "en_us"), "isparta");
    EXPECT_EQ(TextCase_ToLower("ISPARTA", "tr_tr"), "ısparta");
    EXPECT_EQ(TextCase_ToLower("İstanbul", "tr"), "istanbul");
    EXPECT_EQ(TextCase_ToUpper("istanbul", "az"), "İSTANBUL");

    /* only the subtag names the language */
    EXPECT_EQ(TextCase_ToUpper("istanbul", "trv"), "ISTANBUL");
    EXPECT_EQ(TextCase_ToUpper("istanbul", ""), "ISTANBUL");
}

/* The language of the operating system has no part in the texts of the game. */
TEST(TextCaseTest, IgnoresTheDefaultLocale) {
    const icu::Locale locale = icu::Locale::getDefault();
    UErrorCode status = U_ZERO_ERROR;

    icu::Locale::setDefault(icu::Locale("tr", "TR"), status);

    EXPECT_TRUE(U_SUCCESS(status)) << u_errorName(status);
    EXPECT_EQ(TextCase_ToUpper("istanbul é", "en_us"), "ISTANBUL É");
    EXPECT_EQ(TextCase_ToUpper("istanbul é", ""), "ISTANBUL É");
    EXPECT_TRUE(TextCase_IsEqual("I é", "i É"));

    icu::Locale::setDefault(locale, status);
}

TEST(TextCaseTest, CapitalizesTheFirstLetter) {
    EXPECT_EQ(TextCase_Capitalize("tank ABC", "en_us"), "Tank ABC");
    EXPECT_EQ(TextCase_Capitalize("Tank", "en_us"), "Tank");
    EXPECT_EQ(TextCase_Capitalize("a", "en_us"), "A");
    EXPECT_EQ(TextCase_Capitalize("", "en_us"), "");
    EXPECT_EQ(TextCase_Capitalize("завод и ТАНК", "ru_ru"), "Завод и ТАНК");
    EXPECT_EQ(TextCase_Capitalize("istanbul", "tr_tr"), "İstanbul");
    EXPECT_EQ(TextCase_Capitalize("ijsland", "nl_nl"), "IJsland");
    EXPECT_EQ(TextCase_Capitalize("ijsland", "en_us"), "Ijsland");
    EXPECT_EQ(TextCase_Capitalize("e\u0301t\u00E9", "fr_fr"), "E\u0301t\u00E9");

    /* the letter that belongs to the first place of its word, not to capitals alone */
    EXPECT_EQ(TextCase_Capitalize("ǆ", "hr_hr"), "ǅ");

    /* quotation marks in front of the letter are passed over, digits are not */
    EXPECT_EQ(TextCase_Capitalize("«завод»", "ru_ru"), "«Завод»");
    EXPECT_EQ(TextCase_Capitalize("\"tank\"", "en_us"), "\"Tank\"");
    EXPECT_EQ(TextCase_Capitalize("5 tanks", "en_us"), "5 tanks");
}

TEST(TextCaseTest, KeepsInvalidBytes) {
    EXPECT_EQ(TextCase_ToUpper("a\xFF"
                               "b",
                               "en_us"),
              "A\xFF"
              "B");
    EXPECT_EQ(TextCase_ToLower("A\xE2\x82"
                               "B",
                               "en_us"),
              "a\xE2\x82"
              "b");
    EXPECT_EQ(TextCase_Capitalize("a\xC3", "en_us"), "A\xC3");
}

TEST(TextCaseTest, ComparesWithoutCase) {
    EXPECT_TRUE(TextCase_IsEqual("MECHANIZED ASSAULT & exploration", "mechanized assault & EXPLORATION"));
    EXPECT_TRUE(TextCase_IsEqual("", ""));
    EXPECT_FALSE(TextCase_IsEqual("Tank", ""));
    EXPECT_FALSE(TextCase_IsEqual("", "Tank"));
    EXPECT_FALSE(TextCase_IsEqual("Tank", "Tanks"));
    EXPECT_FALSE(TextCase_IsEqual("Tank", "Bank"));

    /* the neighbours of the letters differ by the same bit */
    EXPECT_FALSE(TextCase_IsEqual("[", "{"));
    EXPECT_FALSE(TextCase_IsEqual("@", "`"));

    EXPECT_TRUE(TextCase_IsEqual("жёлтый Завод", "ЖЁЛТЫЙ завод"));
    EXPECT_FALSE(TextCase_IsEqual("жёлтый", "желтый"));
    EXPECT_TRUE(TextCase_IsEqual("Straße", "STRASSE"));
    EXPECT_TRUE(TextCase_IsEqual("ss", "ß"));
    EXPECT_FALSE(TextCase_IsEqual("s", "ß"));
    EXPECT_TRUE(TextCase_IsEqual("ΟΔΟΣ", "οδος"));
    EXPECT_TRUE(TextCase_IsEqual("ĳsland", "Ĳsland"));

    /* the letters i with and without a dot are different ones outside of Turkish */
    EXPECT_FALSE(TextCase_IsEqual("ı", "I"));
    EXPECT_FALSE(TextCase_IsEqual("İ", "i"));
    EXPECT_TRUE(TextCase_IsEqual("İ", "i\u0307"));
}

TEST(TextCaseTest, ComparesAccentsInEveryForm) {
    EXPECT_TRUE(TextCase_IsEqual("\u00E9t\u00E9", "E\u0301T\u00C9"));
    EXPECT_TRUE(TextCase_IsEqual("e\u0301", "\u00C9"));
    EXPECT_FALSE(TextCase_IsEqual("e\u0301", "e"));
    EXPECT_FALSE(TextCase_IsEqual("e", "e\u0301"));

    /* thumbs up with two skin tones */
    EXPECT_TRUE(TextCase_IsEqual("\U0001F44D\U0001F3FD", "\U0001F44D\U0001F3FD"));
    EXPECT_FALSE(TextCase_IsEqual("\U0001F44D\U0001F3FD", "\U0001F44D\U0001F3FE"));
}
