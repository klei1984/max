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

#include <unicode/brkiter.h>
#include <unicode/locid.h>
#include <unicode/ubrk.h>
#include <unicode/uchar.h>
#include <unicode/utext.h>
#include <unicode/utf8.h>

#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <memory>

#include "utf8.hpp"

struct TextWrapSegment {
    int32_t start;
    int32_t end;
    int32_t content_end;
    bool has_spaces;
    bool is_hard;
};

struct TextWrapLayout {
    text_char_width_func glyph_width;
    int32_t width;
    int32_t max_row_count;
    std::vector<std::string> rows;
    int32_t row_width;
    bool new_row;
    bool space;
};

static TextWrapSegment TextWrap_MakeSegment(const std::string& text, int32_t start, int32_t end, bool is_hard);
static std::vector<TextWrapSegment> TextWrap_GetSegments(const std::string& text, const std::string& language);
static std::vector<int32_t> TextWrap_GetGraphemes(const std::string& text, int32_t start, int32_t end);
static int32_t TextWrap_GetWidth(const std::string& text, int32_t start, int32_t end, text_char_width_func glyph_width);
static int32_t TextWrap_FindCut(const std::string& text, int32_t start, int32_t end, const TextWrapLayout& layout);
static void TextWrap_Place(TextWrapLayout& layout, const std::string& text, int32_t start, int32_t end, bool hyphen);
static void TextWrap_PlaceWord(TextWrapLayout& layout, const std::string& text, int32_t start, int32_t end);

/* The piece of text from start to a break opportunity at end. Its content stops before the spaces and the line end
 * that come before the break.
 */
TextWrapSegment TextWrap_MakeSegment(const std::string& text, const int32_t start, const int32_t end,
                                     const bool is_hard) {
    const auto data = reinterpret_cast<const uint8_t*>(text.data());
    TextWrapSegment result{start, end, end, false, is_hard};
    bool is_line_end{true};

    while (is_line_end && result.content_end > start) {
        int32_t position{result.content_end};
        UChar32 code_point;

        U8_PREV_OR_FFFD(data, start, position, code_point);

        const int32_t line_break = u_getIntPropertyValue(code_point, UCHAR_LINE_BREAK);

        is_line_end = line_break == U_LB_MANDATORY_BREAK || line_break == U_LB_CARRIAGE_RETURN ||
                      line_break == U_LB_LINE_FEED || line_break == U_LB_NEXT_LINE;

        if (is_line_end) {
            result.content_end = position;
        }
    }

    const int32_t spaces_end{result.content_end};

    while (result.content_end > start && data[result.content_end - 1] == ' ') {
        --result.content_end;
    }

    result.has_spaces = result.content_end < spaces_end;

    return result;
}

/* The text cut at its line break opportunities by the rules of the language, one piece if ICU fails.
 */
std::vector<TextWrapSegment> TextWrap_GetSegments(const std::string& text, const std::string& language) {
    const int32_t length = static_cast<int32_t>(text.size());
    UErrorCode status{U_ZERO_ERROR};
    icu::LocalUTextPointer utext(utext_openUTF8(nullptr, text.data(), length, &status));
    std::unique_ptr<icu::BreakIterator> iterator(
        icu::BreakIterator::createLineInstance(icu::Locale(language.c_str()), status));
    std::vector<TextWrapSegment> result;
    int32_t start{0};

    if (iterator) {
        iterator->setText(utext.getAlias(), status);
    }

    if (U_FAILURE(status)) {
        iterator.reset();
    }

    do {
        int32_t end{length};
        bool is_hard{false};

        if (iterator) {
            const int32_t boundary = iterator->next();

            if (boundary != icu::BreakIterator::DONE) {
                const int32_t rule = iterator->getRuleStatus();

                end = boundary;
                is_hard = rule >= UBRK_LINE_HARD && rule < UBRK_LINE_HARD_LIMIT;
            }
        }

        result.push_back(TextWrap_MakeSegment(text, start, end, is_hard));
        start = end;

    } while (start < length);

    return result;
}

/* The grapheme cluster boundaries from start to end, code point boundaries if ICU fails.
 */
std::vector<int32_t> TextWrap_GetGraphemes(const std::string& text, const int32_t start, const int32_t end) {
    const auto data = reinterpret_cast<const uint8_t*>(text.data());
    UErrorCode status{U_ZERO_ERROR};
    icu::LocalUTextPointer utext(utext_openUTF8(nullptr, text.data(), static_cast<int64_t>(text.size()), &status));
    std::unique_ptr<icu::BreakIterator> iterator(
        icu::BreakIterator::createCharacterInstance(icu::Locale::getRoot(), status));
    std::vector<int32_t> result{start};
    int32_t position{start};

    if (iterator) {
        iterator->setText(utext.getAlias(), status);
    }

    if (U_FAILURE(status)) {
        iterator.reset();
    }

    while (position < end) {
        const int32_t previous{position};

        if (iterator) {
            position = iterator->following(position);

        } else {
            U8_FWD_1(data, position, end);
        }

        if (position <= previous || position > end) {
            position = end;
        }

        result.push_back(position);
    }

    return result;
}

/* Width of the text from start to end: the advances of its code points added up, U+FFFD for an invalid sequence.
 */
int32_t TextWrap_GetWidth(const std::string& text, const int32_t start, const int32_t end,
                          const text_char_width_func glyph_width) {
    const auto data = reinterpret_cast<const uint8_t*>(text.data());
    int32_t position{start};
    int32_t result{0};

    while (position < end) {
        UChar32 code_point;

        U8_NEXT_OR_FFFD(data, position, end, code_point);

        result += glyph_width(static_cast<uint32_t>(code_point));
    }

    return result;
}

/* Where a word wider than a row is cut for a hyphen: between grapheme clusters, by the rules the original game cut
 * between characters with. Returns start if the word stays whole.
 */
int32_t TextWrap_FindCut(const std::string& text, const int32_t start, const int32_t end,
                         const TextWrapLayout& layout) {
    const int32_t word_width = TextWrap_GetWidth(text, start, end, layout.glyph_width);
    int32_t result{start};

    if (word_width > layout.width && static_cast<int32_t>(layout.rows.size()) < layout.max_row_count - 1) {
        const std::vector<int32_t> graphemes = TextWrap_GetGraphemes(text, start, end);
        const size_t count = graphemes.size() - 1;

        if (count >= 4) {
            const int32_t hyphen_width = layout.glyph_width('-');
            std::vector<int32_t> widths;
            int32_t remaining{layout.width};
            size_t index{count - 2};

            for (size_t i = 0; i < count; ++i) {
                widths.push_back(TextWrap_GetWidth(text, graphemes[i], graphemes[i + 1], layout.glyph_width));
            }

            if (!layout.new_row) {
                remaining -= layout.row_width + (layout.space ? layout.glyph_width(' ') : 0);

                if (remaining < hyphen_width + widths[0] + widths[1]) {
                    remaining = layout.width;
                }
            }

            remaining -= hyphen_width + word_width - widths[count - 2] - widths[count - 1];

            while (index > 1 && remaining < 0) {
                --index;
                remaining += widths[index];
            }

            if (index > 1) {
                result = graphemes[index];
            }
        }
    }

    return result;
}

/* Puts the text from start to end, with a hyphen if asked, at the end of the last row. It goes on a new row instead
 * while rows are left and a new row is due or the text does not fit.
 */
void TextWrap_Place(TextWrapLayout& layout, const std::string& text, const int32_t start, const int32_t end,
                    const bool hyphen) {
    const int32_t space_width = layout.space ? layout.glyph_width(' ') : 0;
    std::string word = text.substr(start, end - start);
    int32_t word_width = TextWrap_GetWidth(text, start, end, layout.glyph_width);

    if (hyphen) {
        word += '-';
        word_width += layout.glyph_width('-');
    }

    if (static_cast<int32_t>(layout.rows.size()) < layout.max_row_count &&
        (layout.new_row || layout.row_width + space_width + word_width > layout.width)) {
        layout.rows.push_back(word);
        layout.row_width = word_width;

    } else {
        if (layout.space) {
            layout.rows.back() += ' ';
        }

        layout.rows.back() += word;
        layout.row_width += space_width + word_width;
    }
}

/* Puts a word on the rows, cut with hyphens where it is wider than a row.
 */
void TextWrap_PlaceWord(TextWrapLayout& layout, const std::string& text, int32_t start, const int32_t end) {
    int32_t cut = TextWrap_FindCut(text, start, end, layout);

    while (cut > start) {
        TextWrap_Place(layout, text, start, cut, true);

        layout.new_row = false;
        layout.space = false;
        start = cut;
        cut = TextWrap_FindCut(text, start, end, layout);
    }

    TextWrap_Place(layout, text, start, end, false);
}

/* The rows of a text wrapped to a width by the line break rules of a language and the layout rules of the original
 * game, which also hide a line feed right after spaces. Words that the rules keep together over a space, as in
 * "Note :", break at the space when they are wider than a row.
 */
std::vector<std::string> TextWrap_SplitText(const char* const text, const std::string& language,
                                            const int32_t max_row_count, const int32_t width,
                                            const text_char_width_func glyph_width) {
    TextWrapLayout layout{glyph_width, width, max_row_count, {}, 0, true, false};

    if (text && max_row_count > 0 && strlen(text) <= INT32_MAX) {
        std::string source;
        bool hides_line_feed{false};

        for (const char* character = text; *character; ++character) {
            if (*character != '\r') {
                source += *character;
            }
        }

        for (const TextWrapSegment& segment : TextWrap_GetSegments(source, language)) {
            if (hides_line_feed && segment.end - segment.start == 1 && source[segment.start] == '\n') {
                layout.new_row = true;
                hides_line_feed = false;

            } else {
                int32_t start{segment.start};

                if (TextWrap_GetWidth(source, start, segment.content_end, glyph_width) > width) {
                    size_t space = source.find(' ', start);

                    while (space < static_cast<size_t>(segment.content_end)) {
                        TextWrap_PlaceWord(layout, source, start, static_cast<int32_t>(space));

                        layout.new_row = false;
                        layout.space = true;
                        start = static_cast<int32_t>(source.find_first_not_of(' ', space));
                        space = source.find(' ', start);
                    }
                }

                TextWrap_PlaceWord(layout, source, start, segment.content_end);

                hides_line_feed = segment.is_hard && segment.has_spaces && source[segment.end - 1] == '\n';
                layout.new_row = segment.is_hard && !hides_line_feed;
                layout.space = segment.has_spaces || layout.new_row;
            }
        }
    }

    return layout.rows;
}

/* Cuts the text after the last user-perceived character (grapheme cluster) that fits in the width.
 */
void TextWrap_CutToWidth(std::string& text, const int32_t width, const text_char_width_func glyph_width) {
    const auto data = reinterpret_cast<const uint8_t*>(text.data());
    const int32_t length = (text.size() <= INT32_MAX) ? static_cast<int32_t>(text.size()) : 0;
    int32_t text_width{0};
    int32_t position{0};
    int32_t fitting{0};

    while (position < length && text_width <= width) {
        UChar32 code_point;

        U8_NEXT_OR_FFFD(data, position, length, code_point);

        text_width += glyph_width(static_cast<uint32_t>(code_point));

        if (text_width <= width) {
            fitting = position;
        }
    }

    utf8_truncate(text, static_cast<size_t>(fitting));
}

/* Splits a text in two rows at the break opportunity that gives them the most even widths. False if it has none.
 */
bool TextWrap_SplitInTwo(const std::string& text, const std::string& language, const text_char_width_func glyph_width,
                         std::string& first_row, std::string& second_row) {
    bool result{false};

    if (text.size() <= INT32_MAX) {
        const std::vector<TextWrapSegment> segments = TextWrap_GetSegments(text, language);
        const int32_t text_end = segments.back().content_end;
        int32_t best_difference{INT32_MAX};

        for (size_t i = 0; i + 1 < segments.size(); ++i) {
            const TextWrapSegment& segment = segments[i];

            if (segment.content_end > 0 && segment.end < text_end) {
                const int32_t difference = std::abs(TextWrap_GetWidth(text, 0, segment.content_end, glyph_width) -
                                                    TextWrap_GetWidth(text, segment.end, text_end, glyph_width));

                if (difference < best_difference) {
                    best_difference = difference;
                    first_row = text.substr(0, segment.content_end);
                    second_row = text.substr(segment.end, text_end - segment.end);
                    result = true;
                }
            }
        }
    }

    return result;
}
