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

#include <unicode/bytestream.h>
#include <unicode/casemap.h>
#include <unicode/stringoptions.h>
#include <unicode/unistr.h>
#include <unicode/unorm2.h>

#include <algorithm>
#include <cstdint>

using TextCaseMapping = void (*)(const char* locale, uint32_t options, icu::StringPiece text, icu::ByteSink& sink,
                                 icu::Edits* edits, UErrorCode& status);

static bool TextCase_IsAscii(const char character);
static bool TextCase_IsLetter(const char character, const char first_letter);
static char TextCase_ToAsciiLower(const char character);
static bool TextCase_HasRuleForI(const std::string& language);
static std::string TextCase_Map(const std::string& text, const std::string& language, const char first_letter,
                                const TextCaseMapping mapping);

bool TextCase_IsAscii(const char character) { return static_cast<uint8_t>(character) < 0x80; }

/* Whether the character is an ASCII letter of the case that starts with the first letter, 'a' or 'A'.
 */
bool TextCase_IsLetter(const char character, const char first_letter) {
    return character >= first_letter && character <= first_letter + ('z' - 'a');
}

char TextCase_ToAsciiLower(const char character) {
    return TextCase_IsLetter(character, 'A') ? static_cast<char>(character ^ 0x20) : character;
}

/* Turkish and Azerbaijani have two letters i, with and without a dot, and the Dutch ij is one letter.
 */
bool TextCase_HasRuleForI(const std::string& language) {
    const std::string_view tag{language.data(), std::min(language.find('_'), language.size())};

    return tag == "tr" || tag == "az" || tag == "nl";
}

/* The text with the letters of one case, given by its first ASCII letter, mapped to the other. Plain ASCII needs no ICU
 * in most languages. The text stays as it is if ICU fails.
 */
std::string TextCase_Map(const std::string& text, const std::string& language, const char first_letter,
                         const TextCaseMapping mapping) {
    std::string result;

    if (std::ranges::all_of(text, TextCase_IsAscii) && !TextCase_HasRuleForI(language)) {
        result = text;

        for (char& character : result) {
            if (TextCase_IsLetter(character, first_letter)) {
                character ^= 0x20;
            }
        }

    } else {
        icu::StringByteSink<std::string> sink(&result, static_cast<int32_t>(text.size()));
        UErrorCode status{U_ZERO_ERROR};

        mapping(language.c_str(), 0, text, sink, nullptr, status);

        if (U_FAILURE(status)) {
            result = text;
        }
    }

    return result;
}

std::string TextCase_ToUpper(const std::string& text, const std::string& language) {
    return TextCase_Map(text, language, 'a', &icu::CaseMap::utf8ToUpper);
}

std::string TextCase_ToLower(const std::string& text, const std::string& language) {
    return TextCase_Map(text, language, 'A', &icu::CaseMap::utf8ToLower);
}

std::string TextCase_Capitalize(const std::string& text, const std::string& language) {
    std::string result;

    if (!text.empty() && (TextCase_IsLetter(text[0], 'a') || TextCase_IsLetter(text[0], 'A')) &&
        (text.size() == 1 || TextCase_IsAscii(text[1])) && !TextCase_HasRuleForI(language)) {
        result = text;
        result[0] = static_cast<char>(result[0] & ~0x20);

    } else {
        icu::StringByteSink<std::string> sink(&result, static_cast<int32_t>(text.size()));
        UErrorCode status{U_ZERO_ERROR};

        icu::CaseMap::utf8ToTitle(language.c_str(), U_TITLECASE_WHOLE_STRING | U_TITLECASE_NO_LOWERCASE, nullptr, text,
                                  sink, nullptr, status);

        if (U_FAILURE(status)) {
            result = text;
        }
    }

    return result;
}

bool TextCase_IsEqual(const std::string_view text1, const std::string_view text2) {
    const size_t size = std::min(text1.size(), text2.size());
    size_t position{0};
    bool result;

    while (position < size && TextCase_IsAscii(text1[position]) &&
           TextCase_ToAsciiLower(text1[position]) == TextCase_ToAsciiLower(text2[position])) {
        ++position;
    }

    if (position == size) {
        result = text1.size() == text2.size();

    } else if (TextCase_IsAscii(text1[position]) && TextCase_IsAscii(text2[position])) {
        result = false;

    } else {
        const auto string1 = icu::UnicodeString::fromUTF8(text1);
        const auto string2 = icu::UnicodeString::fromUTF8(text2);
        UErrorCode status{U_ZERO_ERROR};

        result = unorm_compare(string1.getBuffer(), string1.length(), string2.getBuffer(), string2.length(),
                               U_COMPARE_IGNORE_CASE, &status) == 0;

        if (U_FAILURE(status)) {
            result = text1 == text2;
        }
    }

    return result;
}
