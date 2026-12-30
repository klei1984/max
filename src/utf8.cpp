/* Copyright (c) 2025 M.A.X. Port Team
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

#include <SDL3/SDL.h>
#include <unicode/brkiter.h>
#include <unicode/bytestream.h>
#include <unicode/locid.h>
#include <unicode/normalizer2.h>
#include <unicode/uchar.h>
#include <unicode/utext.h>
#include <unicode/utf8.h>

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <memory>

static std::string utf8_map(const std::string& input, UChar32 (*mapping)(UChar32));
static std::unique_ptr<icu::BreakIterator> utf8_grapheme_iterator(UText* text, UErrorCode& status);
static bool utf8_stands_alone(UChar32 codepoint);

/* The input with each code point mapped on its own, or the input unchanged if it is not valid UTF-8.
 */
std::string utf8_map(const std::string& input, UChar32 (*mapping)(UChar32)) {
    const auto data = reinterpret_cast<const uint8_t*>(input.data());
    bool is_valid = input.size() <= INT32_MAX;
    const int32_t length = is_valid ? static_cast<int32_t>(input.size()) : 0;
    std::string result;

    result.reserve(input.size());

    for (int32_t i = 0; is_valid && i < length;) {
        UChar32 codepoint;

        U8_NEXT(data, i, length, codepoint);

        if (codepoint >= 0) {
            uint8_t bytes[U8_MAX_LENGTH];
            int32_t count{0};

            U8_APPEND_UNSAFE(bytes, count, mapping(codepoint));

            result.append(reinterpret_cast<const char*>(bytes), count);

        } else {
            is_valid = false;
        }
    }

    if (!is_valid) {
        SDL_Log("UTF-8 parse error: invalid UTF-8 string.");

        result = input;
    }

    return result;
}

/* A grapheme cluster iterator over the text, or null if ICU fails.
 */
std::unique_ptr<icu::BreakIterator> utf8_grapheme_iterator(UText* text, UErrorCode& status) {
    std::unique_ptr<icu::BreakIterator> result(
        icu::BreakIterator::createCharacterInstance(icu::Locale::getRoot(), status));

    if (result) {
        result->setText(text, status);
    }

    if (U_FAILURE(status)) {
        result.reset();
    }

    return result;
}

/* Whether the code point joins none of its neighbours to a user-perceived character (grapheme cluster) by itself.
 * Between two such code points there is always a boundary.
 */
bool utf8_stands_alone(const UChar32 codepoint) {
    return codepoint >= 0 && u_getIntPropertyValue(codepoint, UCHAR_GRAPHEME_CLUSTER_BREAK) == U_GCB_OTHER;
}

/* Simple case mappings, one code point for one, the same in every language: file names are looked up with them.
 */
std::string utf8_tolower_str(const std::string& input) { return utf8_map(input, &u_tolower); }

std::string utf8_toupper_str(const std::string& input) { return utf8_map(input, &u_toupper); }

/* Byte offset of the user-perceived character (grapheme cluster) before the byte offset, of the code point before it
 * if ICU fails.
 */
size_t utf8_prev_char_offset(const char* str, size_t byte_offset) {
    const size_t length = str ? strlen(str) : 0;
    size_t result{0};

    if (byte_offset > 0 && length > 0 && length <= INT32_MAX) {
        UErrorCode status{U_ZERO_ERROR};
        icu::LocalUTextPointer text(utext_openUTF8(nullptr, str, static_cast<int64_t>(length), &status));
        const auto iterator = utf8_grapheme_iterator(text.getAlias(), status);
        int32_t position = static_cast<int32_t>(std::min(byte_offset, length));

        if (iterator) {
            position = iterator->preceding(position);

        } else {
            U8_BACK_1(reinterpret_cast<const uint8_t*>(str), 0, position);
        }

        if (position > 0) {
            result = static_cast<size_t>(position);
        }
    }

    return result;
}

/* Byte offset after the user-perceived character (grapheme cluster) that starts at or spans the byte offset, after the
 * code point if ICU fails.
 */
size_t utf8_next_char_offset(const char* str, size_t byte_offset) {
    const size_t length = str ? strlen(str) : 0;
    size_t result{length};

    if (byte_offset < length && length <= INT32_MAX) {
        UErrorCode status{U_ZERO_ERROR};
        icu::LocalUTextPointer text(utext_openUTF8(nullptr, str, static_cast<int64_t>(length), &status));
        const auto iterator = utf8_grapheme_iterator(text.getAlias(), status);
        int32_t position = static_cast<int32_t>(byte_offset);

        if (iterator) {
            position = iterator->following(position);

        } else {
            U8_FWD_1(reinterpret_cast<const uint8_t*>(str), position, static_cast<int32_t>(length));
        }

        if (position > static_cast<int32_t>(byte_offset)) {
            result = static_cast<size_t>(position);
        }
    }

    return result;
}

/* Byte offset of the start of the user-perceived character (grapheme cluster) that starts at or spans the byte offset,
 * of the code point if ICU fails.
 */
size_t utf8_char_start_offset(const std::string_view text, const size_t byte_offset) {
    size_t result{0};

    if (byte_offset >= text.size()) {
        result = text.size();

    } else if (text.size() <= INT32_MAX) {
        const auto data = reinterpret_cast<const uint8_t*>(text.data());
        const auto length = static_cast<int32_t>(text.size());
        int32_t position = static_cast<int32_t>(byte_offset);

        U8_SET_CP_START(data, 0, position);

        if (position > 0) {
            int32_t before{position};
            int32_t after{position};
            UChar32 previous;
            UChar32 next;

            U8_PREV(data, 0, before, previous);
            U8_NEXT(data, after, length, next);

            if (!utf8_stands_alone(previous) || !utf8_stands_alone(next)) {
                UErrorCode status{U_ZERO_ERROR};
                icu::LocalUTextPointer utext(utext_openUTF8(nullptr, text.data(), length, &status));
                const auto iterator = utf8_grapheme_iterator(utext.getAlias(), status);

                if (iterator && !iterator->isBoundary(position)) {
                    position = iterator->preceding(position);
                }
            }
        }

        if (position > 0) {
            result = static_cast<size_t>(position);
        }
    }

    return result;
}

/* True if the text shows nothing: only spaces, separators, controls and format characters. Invalid UTF-8 is not blank.
 */
bool utf8_is_blank(const std::string& input) {
    const auto data = reinterpret_cast<const uint8_t*>(input.data());
    bool result = input.size() <= INT32_MAX;
    const int32_t length = result ? static_cast<int32_t>(input.size()) : 0;

    for (int32_t i = 0; result && i < length;) {
        UChar32 codepoint;

        U8_NEXT(data, i, length, codepoint);

        result = codepoint >= 0 && (U_GET_GC_MASK(codepoint) & (U_GC_Z_MASK | U_GC_CC_MASK | U_GC_CF_MASK)) != 0;
    }

    return result;
}

/* The number of code points, one for each ill-formed sequence. In Normalization Form C this is the number of glyphs.
 */
size_t utf8_count_code_points(const std::string_view input) {
    const auto data = reinterpret_cast<const uint8_t*>(input.data());
    const int32_t length = (input.size() <= INT32_MAX) ? static_cast<int32_t>(input.size()) : 0;
    size_t result{0};

    for (int32_t i = 0; i < length; ++result) {
        U8_FWD_1(data, i, length);
    }

    return result;
}

/* Cuts the text to at most max_bytes bytes, between two user-perceived characters (grapheme clusters), between two code
 * points if ICU fails.
 */
void utf8_truncate(std::string& text, const size_t max_bytes) {
    if (text.size() > max_bytes) {
        text.resize(utf8_char_start_offset(text, max_bytes));
    }
}

/* Cuts the text to at most max_code_points code points, between two user-perceived characters (grapheme clusters),
 * between two code points if ICU fails.
 */
void utf8_truncate_code_points(std::string& text, const size_t max_code_points) {
    const auto data = reinterpret_cast<const uint8_t*>(text.data());
    const int32_t length = (text.size() <= INT32_MAX) ? static_cast<int32_t>(text.size()) : 0;
    int32_t position{0};

    for (size_t i = 0; i < max_code_points && position < length; ++i) {
        U8_FWD_1(data, position, length);
    }

    utf8_truncate(text, static_cast<size_t>(position));
}

/* The text in Unicode Normalization Form C, or the text unchanged if ICU fails. Ill-formed bytes stay as they are.
 */
std::string utf8_nfc(const std::string& input) {
    std::string result;
    bool is_normalized{false};

    if (input.size() <= INT32_MAX) {
        UErrorCode status{U_ZERO_ERROR};
        const icu::Normalizer2* const normalizer = icu::Normalizer2::getNFCInstance(status);

        if (U_SUCCESS(status)) {
            const auto length = static_cast<int32_t>(input.size());
            icu::StringByteSink<std::string> sink(&result, length);

            normalizer->normalizeUTF8(0, icu::StringPiece(input.data(), length), sink, nullptr, status);

            is_normalized = U_SUCCESS(status);
        }
    }

    if (!is_normalized) {
        result = input;
    }

    return result;
}

/* The code points of the text, one U+FFFD for each ill-formed sequence.
 */
std::u32string utf8_decode(const std::string_view input) {
    const auto data = reinterpret_cast<const uint8_t*>(input.data());
    const int32_t length = (input.size() <= INT32_MAX) ? static_cast<int32_t>(input.size()) : 0;
    std::u32string result;

    result.reserve(static_cast<size_t>(length));

    for (int32_t i = 0; i < length;) {
        UChar32 code_point;

        U8_NEXT_OR_FFFD(data, i, length, code_point);

        result.push_back(static_cast<char32_t>(code_point));
    }

    return result;
}

/* Whether the code point has no visible form: a control character or a default ignorable code point.
 */
bool utf8_is_invisible(const char32_t code_point) {
    const auto character = static_cast<UChar32>(code_point);

    return u_charType(character) == U_CONTROL_CHAR ||
           u_hasBinaryProperty(character, UCHAR_DEFAULT_IGNORABLE_CODE_POINT);
}
