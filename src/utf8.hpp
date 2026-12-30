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

#ifndef UTF8_HPP
#define UTF8_HPP

#include <string>
#include <string_view>

std::string utf8_tolower_str(const std::string& input);
std::string utf8_toupper_str(const std::string& input);
size_t utf8_prev_char_offset(const char* str, size_t byte_offset);
size_t utf8_next_char_offset(const char* str, size_t byte_offset);
size_t utf8_char_start_offset(std::string_view text, size_t byte_offset);
bool utf8_is_blank(const std::string& input);
size_t utf8_count_code_points(std::string_view input);
void utf8_truncate(std::string& text, size_t max_bytes);
void utf8_truncate_code_points(std::string& text, size_t max_code_points);
std::string utf8_nfc(const std::string& input);
std::u32string utf8_decode(std::string_view input);
bool utf8_is_invisible(char32_t code_point);

#endif /* UTF8_HPP */
