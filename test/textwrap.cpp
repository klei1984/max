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

#include "textwrap.hpp"

#include <gtest/gtest.h>
#include <unicode/uchar.h>
#include <unicode/utf8.h>

using TextWrapTestRows = std::vector<std::string>;

/* Every character is one pixel wide, combining marks take no room. */
static int32_t TextWrapTest_GlyphWidth(const uint32_t glyph) {
    return u_charType(static_cast<UChar32>(glyph)) == U_NON_SPACING_MARK ? 0 : 1;
}

static TextWrapTestRows TextWrapTest_Split(const char* const text, const int32_t width,
                                           const int32_t max_row_count = 10) {
    return TextWrap_SplitText(text, "en_us", max_row_count, width, &TextWrapTest_GlyphWidth);
}

/* True if the row is valid UTF-8 and does not start with a combining mark. */
static bool TextWrapTest_IsWhole(const std::string& row) {
    const auto data = reinterpret_cast<const uint8_t*>(row.data());
    const int32_t length = static_cast<int32_t>(row.size());
    bool result{true};

    for (int32_t i = 0; result && i < length;) {
        UChar32 code_point;

        U8_NEXT(data, i, length, code_point);

        result = code_point >= 0 && !(i == U8_LENGTH(code_point) && u_charType(code_point) == U_NON_SPACING_MARK);
    }

    return result;
}

TEST(TextWrapTest, WrapsBetweenWords) {
    EXPECT_EQ(TextWrapTest_Split("one two three", 7), (TextWrapTestRows{"one two", "three"}));
    EXPECT_EQ(TextWrapTest_Split("one   two  ", 20), (TextWrapTestRows{"one two"}));
    EXPECT_EQ(TextWrapTest_Split(" one", 20), (TextWrapTestRows{" one"}));
    EXPECT_EQ(TextWrapTest_Split("", 20), (TextWrapTestRows{""}));
    EXPECT_EQ(TextWrap_SplitText("one two", "not a tag", 10, 3, &TextWrapTest_GlyphWidth),
              (TextWrapTestRows{"one", "two"}));
}

TEST(TextWrapTest, BreaksAtLineFeeds) {
    EXPECT_EQ(TextWrapTest_Split("one\ntwo", 20), (TextWrapTestRows{"one", "two"}));
    EXPECT_EQ(TextWrapTest_Split("one\n\ntwo\n", 20), (TextWrapTestRows{"one", "", "two"}));
    EXPECT_EQ(TextWrapTest_Split("one\r\ntwo", 20), (TextWrapTestRows{"one", "two"}));
    EXPECT_EQ(TextWrapTest_Split("one\rtwo", 20), (TextWrapTestRows{"onetwo"}));
}

/* As in the original game, spaces hide the line feed right after them. */
TEST(TextWrapTest, SpacesHideTheLineFeedAfterThem) {
    EXPECT_EQ(TextWrapTest_Split("one \ntwo", 20), (TextWrapTestRows{"one two"}));
    EXPECT_EQ(TextWrapTest_Split("one \n\ntwo", 20), (TextWrapTestRows{"one", "two"}));
    EXPECT_EQ(TextWrapTest_Split("one \n\n\ntwo", 20), (TextWrapTestRows{"one", "", "two"}));
    EXPECT_EQ(TextWrapTest_Split("one \n \ntwo", 20), (TextWrapTestRows{"one  two"}));
}

TEST(TextWrapTest, BreaksAfterHyphens) {
    EXPECT_EQ(TextWrapTest_Split("anti-aircraft gun", 10), (TextWrapTestRows{"anti-", "aircraft", "gun"}));
    EXPECT_EQ(TextWrapTest_Split("anti-aircraft gun", 13), (TextWrapTestRows{"anti-aircraft", "gun"}));
}

/* A colon after a space stays with its word, unless the two are wider than a row. */
TEST(TextWrapTest, KeepsPunctuationWithItsWord) {
    EXPECT_EQ(TextWrapTest_Split("ab Note :", 7), (TextWrapTestRows{"ab", "Note :"}));
    EXPECT_EQ(TextWrapTest_Split("Note :", 4), (TextWrapTestRows{"Note", ":"}));
}

TEST(TextWrapTest, LastRowTakesTheRest) {
    EXPECT_EQ(TextWrapTest_Split("one two three four", 7, 2), (TextWrapTestRows{"one two", "three four"}));
    EXPECT_EQ(TextWrapTest_Split("a\nb\nc", 20, 2), (TextWrapTestRows{"a", "b c"}));
}

TEST(TextWrapTest, CutsWideWordsByGraphemeCluster) {
    EXPECT_EQ(TextWrapTest_Split("ÁÉÍÓÚŐŰ", 5), (TextWrapTestRows{"ÁÉÍÓ-", "ÚŐŰ"}));
    EXPECT_EQ(TextWrapTest_Split("a\u0301e\u0301i\u0301o\u0301u\u0301", 4),
              (TextWrapTestRows{"a\u0301e\u0301i\u0301-", "o\u0301u\u0301"}));
    EXPECT_EQ(TextWrapTest_Split("ab cdefghij", 6), (TextWrapTestRows{"ab cd-", "efghij"}));
}

TEST(TextWrapTest, CutsOnlyLongWordsWithARowLeft) {
    EXPECT_EQ(TextWrapTest_Split("abc", 2), (TextWrapTestRows{"abc"}));
    EXPECT_EQ(TextWrapTest_Split("abcdefgh", 4, 1), (TextWrapTestRows{"abcdefgh"}));
    EXPECT_EQ(TextWrapTest_Split("abcdefgh", 4, 2), (TextWrapTestRows{"abc-", "defgh"}));
}

TEST(TextWrapTest, RowsAreWholeCharacters) {
    const char* const text =
        "Подводная лодка уничтожена. Árvíztűrő tükörfúrógép, e\u0301e\u0301e\u0301e\u0301e\u0301e\u0301 "
        "\U0001F468\u200D\U0001F469\u200D\U0001F467\U0001F468\u200D\U0001F469\u200D\U0001F467 Überschallflugzeug";

    for (int32_t width = 1; width <= 40; ++width) {
        for (const std::string& row : TextWrapTest_Split(text, width, 100)) {
            EXPECT_TRUE(TextWrapTest_IsWhole(row)) << "width " << width << ": " << row;
        }
    }
}

static std::string TextWrapTest_Cut(std::string text, const int32_t width) {
    TextWrap_CutToWidth(text, width, &TextWrapTest_GlyphWidth);

    return text;
}

TEST(TextWrapTest, CutsToAWidth) {
    EXPECT_EQ(TextWrapTest_Cut("Tank", 5), "Tank");
    EXPECT_EQ(TextWrapTest_Cut("Tank", 4), "Tank");
    EXPECT_EQ(TextWrapTest_Cut("Tank", 3), "Tan");
    EXPECT_EQ(TextWrapTest_Cut("Tank", 0), "");
    EXPECT_EQ(TextWrapTest_Cut("", 0), "");
    EXPECT_EQ(TextWrapTest_Cut("Завод", 3), "Зав");

    /* q and a combining acute accent, which takes no room */
    EXPECT_EQ(TextWrapTest_Cut("aq\u0301b", 2), "aq\u0301");
    EXPECT_EQ(TextWrapTest_Cut("aq\u0301b", 1), "a");

    /* two flags of two regional indicators each */
    EXPECT_EQ(TextWrapTest_Cut("\U0001F1ED\U0001F1FA\U0001F1E9\U0001F1EA", 3), "\U0001F1ED\U0001F1FA");
}

TEST(TextWrapTest, SplitsInTwoNearTheMiddle) {
    std::string first_row;
    std::string second_row;

    EXPECT_TRUE(TextWrap_SplitInTwo("one two three four", "en_us", &TextWrapTest_GlyphWidth, first_row, second_row));
    EXPECT_EQ(first_row, "one two");
    EXPECT_EQ(second_row, "three four");

    EXPECT_TRUE(TextWrap_SplitInTwo("anti-aircraft ", "en_us", &TextWrapTest_GlyphWidth, first_row, second_row));
    EXPECT_EQ(first_row, "anti-");
    EXPECT_EQ(second_row, "aircraft");

    EXPECT_TRUE(
        TextWrap_SplitInTwo("Подводная лодка уничтожена", "ru_ru", &TextWrapTest_GlyphWidth, first_row, second_row));
    EXPECT_EQ(first_row, "Подводная лодка");
    EXPECT_EQ(second_row, "уничтожена");

    EXPECT_FALSE(TextWrap_SplitInTwo("nothing", "en_us", &TextWrapTest_GlyphWidth, first_row, second_row));
    EXPECT_FALSE(TextWrap_SplitInTwo("nothing \n", "en_us", &TextWrapTest_GlyphWidth, first_row, second_row));
}
