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

#include "utf8.hpp"

#include <gtest/gtest.h>

TEST(Utf8Test, CaseMapping) {
    EXPECT_EQ(utf8_tolower_str("MAXINT.MVE"), "maxint.mve");
    EXPECT_EQ(utf8_toupper_str("save1.dta"), "SAVE1.DTA");
    EXPECT_EQ(utf8_tolower_str("\u00C4\u00D6\u00DC\u0150"), "\u00E4\u00F6\u00FC\u0151");
    EXPECT_EQ(utf8_toupper_str("\u00E9t\u00E9"), "\u00C9T\u00C9");
    EXPECT_EQ(utf8_toupper_str("\u043F\u0440\u0438\u0432\u0435\u0442"), "\u041F\u0420\u0418\u0412\u0415\u0422");
    EXPECT_EQ(utf8_tolower_str(""), "");
    EXPECT_EQ(utf8_tolower_str("123 _-."), "123 _-.");
}

TEST(Utf8Test, CaseMappingKeepsInvalidInput) {
    EXPECT_EQ(utf8_tolower_str("A\xFF"
                               "B"),
              "A\xFF"
              "B");
    EXPECT_EQ(utf8_toupper_str("a\xC3"), "a\xC3");
}

TEST(Utf8Test, StepsByCodePoint) {
    const char* text = "a\u00E9\u043F";

    EXPECT_EQ(utf8_next_char_offset(text, 0), 1u);
    EXPECT_EQ(utf8_next_char_offset(text, 1), 3u);
    EXPECT_EQ(utf8_next_char_offset(text, 3), 5u);
    EXPECT_EQ(utf8_next_char_offset(text, 5), 5u);
    EXPECT_EQ(utf8_prev_char_offset(text, 5), 3u);
    EXPECT_EQ(utf8_prev_char_offset(text, 3), 1u);
    EXPECT_EQ(utf8_prev_char_offset(text, 1), 0u);
    EXPECT_EQ(utf8_prev_char_offset(text, 0), 0u);
}

TEST(Utf8Test, StepsByGraphemeCluster) {
    /* e and a combining acute accent */
    const char* combining = "ae\u0301b";

    EXPECT_EQ(utf8_next_char_offset(combining, 1), 4u);
    EXPECT_EQ(utf8_prev_char_offset(combining, 4), 1u);

    /* two flags of two regional indicators each */
    const char* flags = "\U0001F1ED\U0001F1FA\U0001F1E9\U0001F1EA";

    EXPECT_EQ(utf8_next_char_offset(flags, 0), 8u);
    EXPECT_EQ(utf8_next_char_offset(flags, 8), 16u);
    EXPECT_EQ(utf8_prev_char_offset(flags, 16), 8u);
    EXPECT_EQ(utf8_prev_char_offset(flags, 8), 0u);

    /* a carriage return and a line feed */
    const char* line_end = "a\r\nb";

    EXPECT_EQ(utf8_next_char_offset(line_end, 1), 3u);
    EXPECT_EQ(utf8_prev_char_offset(line_end, 3), 1u);
}

TEST(Utf8Test, StepsOverInvalidBytes) {
    const char* text =
        "a\xFF"
        "b";

    EXPECT_EQ(utf8_next_char_offset(text, 0), 1u);
    EXPECT_EQ(utf8_next_char_offset(text, 1), 2u);
    EXPECT_EQ(utf8_prev_char_offset(text, 2), 1u);
    EXPECT_EQ(utf8_prev_char_offset(text, 3), 2u);
    EXPECT_EQ(utf8_next_char_offset(nullptr, 0), 0u);
    EXPECT_EQ(utf8_prev_char_offset(nullptr, 2), 0u);
}

TEST(Utf8Test, Blank) {
    EXPECT_TRUE(utf8_is_blank(""));
    EXPECT_TRUE(utf8_is_blank(" \t\u00A0\u2028"));
    EXPECT_FALSE(utf8_is_blank(" a "));
    EXPECT_FALSE(utf8_is_blank("\xFF"));
}
