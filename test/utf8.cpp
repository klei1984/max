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
#include <unicode/brkiter.h>
#include <unicode/locid.h>
#include <unicode/utext.h>

#include <memory>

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

/* File names map one code point for one, so sharp s does not become SS. */
TEST(Utf8Test, CaseMappingByCodePoint) {
    EXPECT_EQ(utf8_toupper_str("straße"), "STRAßE");
    EXPECT_EQ(utf8_tolower_str("ẞ"), "ß");
    EXPECT_EQ(utf8_tolower_str("İ"), "i");
    EXPECT_EQ(utf8_toupper_str("ı"), "I");
}

/* File names do not change with the language, Turkish has no part in them. */
TEST(Utf8Test, CaseMappingIgnoresTheLocale) {
    const icu::Locale locale = icu::Locale::getDefault();
    UErrorCode status = U_ZERO_ERROR;

    icu::Locale::setDefault(icu::Locale("tr", "TR"), status);

    EXPECT_TRUE(U_SUCCESS(status)) << u_errorName(status);
    EXPECT_EQ(utf8_toupper_str("istasyon.dta"), "ISTASYON.DTA");
    EXPECT_EQ(utf8_tolower_str("ISTASYON.DTA"), "istasyon.dta");

    icu::Locale::setDefault(locale, status);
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

    /* o with a diaeresis and a macron */
    const char* stacked = "ȫb";

    EXPECT_EQ(utf8_next_char_offset(stacked, 0), 5u);
    EXPECT_EQ(utf8_next_char_offset(stacked, 1), 5u);
    EXPECT_EQ(utf8_prev_char_offset(stacked, 5), 0u);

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

TEST(Utf8Test, StepsOverEmojiSequences) {
    /* man, woman and girl joined by zero width joiners */
    const char* family = "\U0001F468‍\U0001F469‍\U0001F467a";

    EXPECT_EQ(utf8_next_char_offset(family, 0), 18u);
    EXPECT_EQ(utf8_next_char_offset(family, 18), 19u);
    EXPECT_EQ(utf8_prev_char_offset(family, 18), 0u);
    EXPECT_EQ(utf8_prev_char_offset(family, 19), 18u);

    /* thumbs up with a skin tone */
    const char* thumbs = "a\U0001F44D\U0001F3FD";

    EXPECT_EQ(utf8_next_char_offset(thumbs, 1), 9u);
    EXPECT_EQ(utf8_prev_char_offset(thumbs, 9), 1u);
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

    /* the bytes of a truncated sequence step together */
    const char* truncated =
        "a\xE2\x82"
        "b";

    EXPECT_EQ(utf8_next_char_offset(truncated, 1), 3u);
    EXPECT_EQ(utf8_prev_char_offset(truncated, 3), 1u);
}

TEST(Utf8Test, Blank) {
    EXPECT_TRUE(utf8_is_blank(""));
    EXPECT_TRUE(utf8_is_blank(" \t\u00A0\u2028"));
    EXPECT_TRUE(utf8_is_blank("\u3000\u2029\u200B\uFEFF\u0085"));
    EXPECT_FALSE(utf8_is_blank(" a "));
    EXPECT_FALSE(utf8_is_blank("\xFF"));
    EXPECT_FALSE(utf8_is_blank(" \xC3"));
}

static std::string Utf8Test_Truncate(std::string text, const size_t max_bytes) {
    utf8_truncate(text, max_bytes);

    return text;
}

TEST(Utf8Test, TruncatesBetweenCharacters) {
    EXPECT_EQ(Utf8Test_Truncate("abc", 5), "abc");
    EXPECT_EQ(Utf8Test_Truncate("abc", 3), "abc");
    EXPECT_EQ(Utf8Test_Truncate("abc", 2), "ab");
    EXPECT_EQ(Utf8Test_Truncate("abc", 0), "");
    EXPECT_EQ(Utf8Test_Truncate("", 0), "");

    /* letters of two bytes */
    EXPECT_EQ(Utf8Test_Truncate("ддд", 1), "");
    EXPECT_EQ(Utf8Test_Truncate("ддд", 2), "д");
    EXPECT_EQ(Utf8Test_Truncate("ддд", 3), "д");
    EXPECT_EQ(Utf8Test_Truncate("ддд", 5), "дд");
}

TEST(Utf8Test, TruncatesBetweenGraphemeClusters) {
    /* e and a combining acute accent */
    EXPECT_EQ(Utf8Test_Truncate("e\u0301e\u0301", 5), "e\u0301");
    EXPECT_EQ(Utf8Test_Truncate("e\u0301e\u0301", 2), "");

    /* man, woman and girl joined by zero width joiners */
    EXPECT_EQ(Utf8Test_Truncate("\U0001F468\u200D\U0001F469\u200D\U0001F467a", 17), "");
    EXPECT_EQ(Utf8Test_Truncate("\U0001F468\u200D\U0001F469\u200D\U0001F467a", 18),
              "\U0001F468\u200D\U0001F469\u200D\U0001F467");

    /* two flags of two regional indicators each */
    EXPECT_EQ(Utf8Test_Truncate("\U0001F1ED\U0001F1FA\U0001F1E9\U0001F1EA", 15), "\U0001F1ED\U0001F1FA");

    /* a carriage return and a line feed */
    EXPECT_EQ(Utf8Test_Truncate("a\r\nb", 2), "a");
}

/* The short way for characters that join nothing cuts where the grapheme cluster iterator does. */
TEST(Utf8Test, CutsWhereTheIteratorHasABoundary) {
    const std::string texts[] = {
        "Builds fighters, ground attack planes, and air transports.",
        "Завод воздушной техники построен на 45,67",
        "e\u0301a\u0308\u0323o\u0301\u0301x",
        "a\U0001F468\u200D\U0001F469\u200D\U0001F467b\U0001F44D\U0001F3FDc",
        "\U0001F1ED\U0001F1FA\U0001F1E9\U0001F1EAx",
        "\u1112\u1161\u11AB\uD55C\uAE00",
        "\u0915\u094D\u0937\u093F\u0924\u094D",
        "\u0600a\u0E33\u0E40",
        "a\r\nb\n",
        "ab\xC3\x28\xE2\x82zz\xF0\x9F\x98",
    };

    for (const std::string& text : texts) {
        UErrorCode status = U_ZERO_ERROR;
        icu::LocalUTextPointer utext(utext_openUTF8(nullptr, text.data(), static_cast<int64_t>(text.size()), &status));
        const std::unique_ptr<icu::BreakIterator> iterator(
            icu::BreakIterator::createCharacterInstance(icu::Locale::getRoot(), status));

        ASSERT_TRUE(U_SUCCESS(status)) << u_errorName(status);

        iterator->setText(utext.getAlias(), status);

        size_t boundary{0};

        for (size_t offset = 0; offset <= text.size(); ++offset) {
            if (iterator->isBoundary(static_cast<int32_t>(offset))) {
                boundary = offset;
            }

            EXPECT_EQ(utf8_char_start_offset(text, offset), boundary) << text << " at " << offset;
        }

        EXPECT_EQ(utf8_char_start_offset(text, text.size() + 1), text.size());
    }
}

TEST(Utf8Test, CountsCodePoints) {
    EXPECT_EQ(utf8_count_code_points(""), 0u);
    EXPECT_EQ(utf8_count_code_points("abc"), 3u);
    EXPECT_EQ(utf8_count_code_points("\u00E9\u043F\u20AC\U0001F600"), 4u);

    /* e and a combining acute accent */
    EXPECT_EQ(utf8_count_code_points("e\u0301"), 2u);
    EXPECT_EQ(utf8_count_code_points(utf8_nfc("e\u0301")), 1u);

    /* one for each maximal subpart */
    EXPECT_EQ(utf8_count_code_points("a\xE2\x82"
                                     "b"),
              3u);
    EXPECT_EQ(utf8_count_code_points("\xC0\x80"), 2u);
}

static std::string Utf8Test_TruncateCodePoints(std::string text, const size_t max_code_points) {
    utf8_truncate_code_points(text, max_code_points);

    return text;
}

TEST(Utf8Test, TruncatesByCodePoints) {
    EXPECT_EQ(Utf8Test_TruncateCodePoints("abc", 4), "abc");
    EXPECT_EQ(Utf8Test_TruncateCodePoints("abc", 3), "abc");
    EXPECT_EQ(Utf8Test_TruncateCodePoints("abc", 2), "ab");
    EXPECT_EQ(Utf8Test_TruncateCodePoints("abc", 0), "");
    EXPECT_EQ(Utf8Test_TruncateCodePoints("", 0), "");

    /* letters of one, two, three and four bytes count the same */
    EXPECT_EQ(Utf8Test_TruncateCodePoints("ддд", 2), "дд");
    EXPECT_EQ(Utf8Test_TruncateCodePoints("a\u00E9\u20AC\U0001F600z", 4), "a\u00E9\u20AC\U0001F600");

    /* e and a combining acute accent that have no code point of their own stay together */
    EXPECT_EQ(Utf8Test_TruncateCodePoints("q\u0301q\u0301", 3), "q\u0301");
    EXPECT_EQ(Utf8Test_TruncateCodePoints("q\u0301q\u0301", 1), "");

    /* man, woman and girl joined by zero width joiners */
    EXPECT_EQ(Utf8Test_TruncateCodePoints("a\U0001F468\u200D\U0001F469\u200D\U0001F467b", 5), "a");
    EXPECT_EQ(Utf8Test_TruncateCodePoints("a\U0001F468\u200D\U0001F469\u200D\U0001F467b", 6),
              "a\U0001F468\u200D\U0001F469\u200D\U0001F467");
}

TEST(Utf8Test, TruncatesInvalidBytesAsCharacters) {
    EXPECT_EQ(Utf8Test_Truncate("ab\xFF\xFE", 3), "ab\xFF");

    /* the bytes of a truncated sequence stay together */
    EXPECT_EQ(Utf8Test_Truncate("a\xE2\x82"
                                "b",
                                2),
              "a");
    EXPECT_EQ(Utf8Test_Truncate("a\xE2\x82"
                                "b",
                                3),
              "a\xE2\x82");
}

TEST(Utf8Test, ComposesToNfc) {
    EXPECT_EQ(utf8_nfc(""), "");
    EXPECT_EQ(utf8_nfc("abc"), "abc");

    /* e and a combining acute accent */
    EXPECT_EQ(utf8_nfc("e\u0301"), "\u00E9");
    EXPECT_EQ(utf8_nfc("\u00E9"), "\u00E9");

    /* o and a combining double acute accent */
    EXPECT_EQ(utf8_nfc("o\u030B"), "\u0151");

    /* a dot above and a dot below in canonical order */
    EXPECT_EQ(utf8_nfc("q\u0307\u0323"), "q\u0323\u0307");

    /* the angstrom sign */
    EXPECT_EQ(utf8_nfc("\u212B"), "\u00C5");

    /* Hangul jamo */
    EXPECT_EQ(utf8_nfc("\u1100\u1161"), "\uAC00");
}

TEST(Utf8Test, KeepsInvalidBytesInNfc) {
    EXPECT_EQ(utf8_nfc("a\xFF"
                       "e\u0301"),
              "a\xFF\u00E9");
}

TEST(Utf8Test, DecodesCodePoints) {
    EXPECT_EQ(utf8_decode(""), U"");
    EXPECT_EQ(utf8_decode("a\u00E9\u20AC\U0001F600"), U"a\u00E9\u20AC\U0001F600");
}

TEST(Utf8Test, DecodesInvalidBytesAsReplacementCharacters) {
    /* one U+FFFD for each maximal subpart */
    EXPECT_EQ(utf8_decode("a\xFF"
                          "b"),
              U"a\uFFFDb");
    EXPECT_EQ(utf8_decode("a\xE2\x82"
                          "b"),
              U"a\uFFFDb");
    EXPECT_EQ(utf8_decode("a\xF0\x9F"), U"a\uFFFD");
    EXPECT_EQ(utf8_decode("\xC0\x80"), U"\uFFFD\uFFFD");
    EXPECT_EQ(utf8_decode("\xED\xA0\x80"), U"\uFFFD\uFFFD\uFFFD");
}

TEST(Utf8Test, FindsInvisibleCodePoints) {
    /* controls */
    EXPECT_TRUE(utf8_is_invisible(U'\n'));
    EXPECT_TRUE(utf8_is_invisible(U'\t'));
    EXPECT_TRUE(utf8_is_invisible(U'\x85'));

    /* soft hyphen, zero width space, zero width joiner, byte order mark */
    EXPECT_TRUE(utf8_is_invisible(U'\u00AD'));
    EXPECT_TRUE(utf8_is_invisible(U'\u200B'));
    EXPECT_TRUE(utf8_is_invisible(U'\u200D'));
    EXPECT_TRUE(utf8_is_invisible(U'\uFEFF'));

    EXPECT_FALSE(utf8_is_invisible(U' '));
    EXPECT_FALSE(utf8_is_invisible(U'a'));
    EXPECT_FALSE(utf8_is_invisible(U'\u00A0'));
    EXPECT_FALSE(utf8_is_invisible(U'\uFFFD'));
}
