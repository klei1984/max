/* Copyright (c) 2021 M.A.X. Port Team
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

#ifndef TEXT_HPP
#define TEXT_HPP

#include <string>
#include <vector>

#include "fonts.hpp"
#include "gnw.h"
#include "message.hpp"

extern uint32_t Text_TypeWriter_CharacterTimeMs;
extern uint32_t Text_TypeWriter_BeepTimeMs;

/* The rows of a text in the current font, none without a text.
 */
[[nodiscard]] std::vector<std::string> Text_SplitText(const char* text, int32_t max_row_count, int32_t width);

void Text_TextBox(uint8_t* buffer, uint16_t length, const char* text, int32_t ulx, int32_t uly, int32_t width,
                  int32_t height, int32_t color, bool horizontal_align = false, bool vertical_align = true);

void Text_TextBox(WindowInfo* window, const char* text, int32_t ulx, int32_t uly, int32_t width, int32_t height,
                  bool horizontal_align = false, bool vertical_align = true, FontColor color = Fonts_GoldColor);

void Text_TextLine(WindowInfo* window, const char* str, int32_t ulx, int32_t uly, int32_t swidth,
                   bool horizontal_align = false, FontColor color = Fonts_GoldColor);

/* Draws a label in the middle of its box. A label that would pass the limit on its right starts further left.
 * Returns the place where it starts.
 */
int32_t Text_Label(WindowInfo* window, const char* text, int32_t ulx, int32_t uly, int32_t width, int32_t height,
                   int32_t limit);

void Text_TypeWriter_TextBox(WindowInfo* window, const char* text, int32_t ulx, int32_t uly, int32_t width,
                             int32_t alignment);

void Text_TypeWriter_TextBoxMultiLineWrapText(WindowInfo* window, const char* text, int32_t ulx, int32_t uly,
                                              int32_t width, int32_t height, int32_t alignment);

void Text_AutofitTextBox(uint8_t* buffer, uint16_t pitch, const char* text, Rect* text_area, Rect* draw_area,
                         int32_t color, bool horizontal_align);

bool Text_HasGlyphs(const char* text);

/* The text of a message in the active language.
 */
[[nodiscard]] std::string Text_Format(const Message& message);

#endif /* TEXT_HPP */
