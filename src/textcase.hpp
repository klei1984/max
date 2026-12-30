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

#ifndef TEXTCASE_HPP
#define TEXTCASE_HPP

#include <string>
#include <string_view>

/* Upper and lower case for texts that the player sees, by the rules of the language: the German sharp s becomes SS and
 * the Turkish i keeps its dot. File names have simpler rules, see utf8.hpp.
 */
[[nodiscard]] std::string TextCase_ToUpper(const std::string& text, const std::string& language);
[[nodiscard]] std::string TextCase_ToLower(const std::string& text, const std::string& language);

/* The text with a capital first letter, the rest as it is.
 */
[[nodiscard]] std::string TextCase_Capitalize(const std::string& text, const std::string& language);

/* Whether the texts differ in nothing but their case, by the same rules in every language. The sharp s equals ss, and
 * a letter with an accent equals the letter and the accent on their own.
 */
[[nodiscard]] bool TextCase_IsEqual(std::string_view text1, std::string_view text2);

#endif /* TEXTCASE_HPP */
