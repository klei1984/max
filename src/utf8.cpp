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
#include <utf8proc.h>

#include <cstring>

static utf8proc_int32_t utf8_tolower_codepoint(utf8proc_int32_t codepoint, void* data);
static utf8proc_int32_t utf8_toupper_codepoint(utf8proc_int32_t codepoint, void* data);
static std::string utf8_map(const std::string& input, utf8proc_custom_func mapping);
static void utf8_grapheme_bounds(const char* str, size_t byte_offset, size_t& previous, size_t& next);

utf8proc_int32_t utf8_tolower_codepoint(utf8proc_int32_t codepoint, void*) { return utf8proc_tolower(codepoint); }

utf8proc_int32_t utf8_toupper_codepoint(utf8proc_int32_t codepoint, void*) { return utf8proc_toupper(codepoint); }

/* The input with each code point mapped on its own, or the input unchanged if it is not valid UTF-8.
 */
std::string utf8_map(const std::string& input, utf8proc_custom_func mapping) {
    utf8proc_uint8_t* output{nullptr};
    const utf8proc_ssize_t length = utf8proc_map_custom(reinterpret_cast<const utf8proc_uint8_t*>(input.data()),
                                                        input.size(), &output, 0, mapping, nullptr);

    if (length < 0) {
        SDL_Log("UTF-8 parse error: %s.", utf8proc_errmsg(length));

        return input;
    }

    std::string result(reinterpret_cast<const char*>(output), length);

    utf8proc_free(output);

    return result;
}

/* The grapheme cluster boundaries nearest before and after a byte offset. An invalid byte is a cluster of its own.
 */
void utf8_grapheme_bounds(const char* str, size_t byte_offset, size_t& previous, size_t& next) {
    const auto data = reinterpret_cast<const utf8proc_uint8_t*>(str);
    const auto length = static_cast<utf8proc_ssize_t>(strlen(str));
    utf8proc_int32_t state{0};
    utf8proc_int32_t last_codepoint{-1};

    previous = 0;
    next = length;

    for (utf8proc_ssize_t i = 0; i < length;) {
        utf8proc_int32_t codepoint;
        utf8proc_ssize_t bytes_read = utf8proc_iterate(data + i, length - i, &codepoint);
        bool is_boundary;

        if (bytes_read < 0) {
            bytes_read = 1;
            codepoint = -1;
            is_boundary = true;
            state = 0;

        } else {
            is_boundary = last_codepoint < 0 || utf8proc_grapheme_break_stateful(last_codepoint, codepoint, &state);
        }

        if (is_boundary) {
            if (static_cast<size_t>(i) < byte_offset) {
                previous = i;

            } else if (static_cast<size_t>(i) > byte_offset) {
                next = i;

                return;
            }
        }

        last_codepoint = codepoint;
        i += bytes_read;
    }
}

std::string utf8_tolower_str(const std::string& input) { return utf8_map(input, &utf8_tolower_codepoint); }

std::string utf8_toupper_str(const std::string& input) { return utf8_map(input, &utf8_toupper_codepoint); }

/* Byte offset of the user-perceived character (grapheme cluster) before the byte offset.
 */
size_t utf8_prev_char_offset(const char* str, size_t byte_offset) {
    size_t previous{0};

    if (str && byte_offset > 0) {
        size_t next;

        utf8_grapheme_bounds(str, byte_offset, previous, next);
    }

    return previous;
}

/* Byte offset after the user-perceived character (grapheme cluster) that starts at or spans the byte offset.
 */
size_t utf8_next_char_offset(const char* str, size_t byte_offset) {
    if (!str) {
        return 0;
    }

    const size_t length = strlen(str);
    size_t next{length};

    if (byte_offset < length) {
        size_t previous;

        utf8_grapheme_bounds(str, byte_offset, previous, next);
    }

    return next;
}

bool utf8_is_blank(const std::string& input) {
    if (input.empty()) {
        return true;
    }

    const auto data = reinterpret_cast<const utf8proc_uint8_t*>(input.data());
    utf8proc_ssize_t length = input.size();

    for (utf8proc_ssize_t i = 0; i < length;) {
        utf8proc_int32_t codepoint;
        utf8proc_ssize_t bytes_read = utf8proc_iterate(data + i, length - i, &codepoint);

        if (bytes_read < 0) {
            /* Invalid UTF-8 sequence, treat as non-blank */
            return false;
        }

        utf8proc_category_t category = utf8proc_category(codepoint);

        if (category != UTF8PROC_CATEGORY_ZS && category != UTF8PROC_CATEGORY_ZL && category != UTF8PROC_CATEGORY_ZP &&
            category != UTF8PROC_CATEGORY_CC && category != UTF8PROC_CATEGORY_CF) {
            return false;
        }

        i += bytes_read;
    }

    return true;
}
