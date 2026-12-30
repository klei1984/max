/* Copyright (c) 2020 M.A.X. Port Team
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

#include "text.hpp"

#include <ft2build.h>
#include FT_FREETYPE_H
#include <unicode/utf8.h>

#include <algorithm>
#include <array>
#include <set>

#include "language.hpp"
#include "point.hpp"
#include "resource_manager.hpp"
#include "sound_manager.hpp"
#include "textwrap.hpp"
#include "utf8.hpp"

#define TEXT_FONT_MANAGER_COUNT 10
#define TEXT_FONT_META(id, height) {(id), (height)}
#define TEXT_DEFAULT_GLYPH {nullptr, 0, 0, 0, 0, 0, 0}
#define TEXT_GLYPH_METRICS_SCALE (64)
#define TEXT_REPLACEMENT_GLYPH (U'?')
#define TEXT_GLYPH_PAGE_SIZE 256

typedef void (*text_font_func)(int32_t);

typedef struct FontMgr {
    int32_t low_font_num;
    int32_t high_font_num;
    text_font_func text_font;
    text_to_buf_func text_to_buf;
    text_height_func text_height;
    text_width_func text_width;
    text_char_width_func text_char_width;
    text_mono_width_func text_mono_width;
    text_spacing_func text_spacing;
    text_size_func text_size;
} FontMgr, *FontMgrPtr;

static void Text_LoadFontTTF(int32_t n, FT_Library library, struct Font& font);
static void Text_SetFontTTF(int32_t font_num);
static int32_t Text_FontExistsTTF(int32_t font_num, FontMgrPtr* mgr);
static void Text_BlitTTF(uint8_t* buf, const char* str, int32_t swidth, int32_t fullw, int32_t color);
static int32_t Text_GetHeightTTF(void);
static int32_t Text_GetWidthTTF(const char* str);
static int32_t Text_GetGlyphWidthTTF(uint32_t glyph);
static int32_t Text_GetMonospaceWidthTTF(const char* str);
static int32_t Text_GetSpacingTTF(void);
static int32_t Text_GetSizeTTF(const char* str);
static bool Text_FitBounds(Rect* output, Rect* bounds1, Rect* bounds2);
static bool Text_IsFitting(Rect* bounds1, Rect* bounds2);
static void Text_AddGlyph(struct Font& font, Uint32 key, const struct FontGlyph& glyph);
static inline const struct FontGlyph* Text_FindGlyph(const struct Font& font, Uint32 key);
static inline const struct FontGlyph& Text_GetGlyph(Uint32 key);
static inline Uint32 Text_GetNextCodePoint(const char* str, int32_t& position);

struct FontGlyph {
    uint8_t* buffer;
    uint16_t width;
    uint16_t height;
    int16_t pitch;
    int16_t ulx;
    int16_t uly;
    int16_t advance;
};

struct FontMeta {
    int32_t id;
    int32_t height;
};

/* The numbers of the glyphs of 256 code points in a row, 0 for those that the font lacks.
 */
using FontGlyphPage = std::array<uint16_t, TEXT_GLYPH_PAGE_SIZE>;

/* The first glyph of a font draws nothing and stands for the missing ones, and its first page holds no glyphs. The page
 * index has the number of the page for every 256 code points.
 */
struct Font {
    int32_t ascender;
    int32_t max_width;
    int32_t max_height;
    std::vector<struct FontGlyph> glyphs;
    std::vector<FontGlyphPage> pages;
    std::vector<uint16_t> page_index;
};

const struct FontMeta Text_FontMetas[] = {
    TEXT_FONT_META(GNW_TEXT_FONT_0, 10), TEXT_FONT_META(GNW_TEXT_FONT_1, 16), TEXT_FONT_META(GNW_TEXT_FONT_2, 9),
    TEXT_FONT_META(GNW_TEXT_FONT_3, 9),  TEXT_FONT_META(GNW_TEXT_FONT_4, 11), TEXT_FONT_META(GNW_TEXT_FONT_5, 10),
    TEXT_FONT_META(GNW_TEXT_FONT_6, 16),
};

static struct Font Text_Fonts[GNW_TEXT_FONT_COUNT];
static struct FontMgr Text_FontManagers[TEXT_FONT_MANAGER_COUNT];
static int32_t Text_TotalManagers;
static struct Font* Text_CurrentFont;
static int32_t Text_CurrentFontIndex = -1;

text_to_buf_func Text_Blit;
text_height_func Text_GetHeight;
text_width_func Text_GetWidth;
text_char_width_func Text_GetGlyphWidth;
text_mono_width_func Text_GetMonospaceWidth;
text_spacing_func Text_GetSpacing;
text_size_func Text_GetSize;

uint32_t Text_TypeWriter_CharacterTimeMs = 50;
uint32_t Text_TypeWriter_BeepTimeMs = 100;

int32_t Text_Init(void) {
    FT_Library Text_Library;
    struct FontMgr manager = {GNW_TEXT_FONT_0,    GNW_TEXT_FONT_9,  Text_SetFontTTF,       Text_BlitTTF,
                              Text_GetHeightTTF,  Text_GetWidthTTF, Text_GetGlyphWidthTTF, Text_GetMonospaceWidthTTF,
                              Text_GetSpacingTTF, Text_GetSizeTTF};

    if (FT_Init_FreeType(&Text_Library)) {
        SDL_Log("%s", _(6a9c));

        return -1;
    }

    int32_t first_font = -1;
    int32_t result;

    Text_TotalManagers = 0;

    for (int32_t i = GNW_TEXT_FONT_0; i < GNW_TEXT_FONT_COUNT; ++i) {
        Text_LoadFontTTF(i, Text_Library, Text_Fonts[i]);

        if (Text_Fonts[i].glyphs.size()) {
            if (first_font == -1) {
                first_font = i;
            }
        }
    }

    if (first_font != -1) {
        result = Text_AddManager(&manager);

        if (result != -1) {
            Text_SetFont(first_font);

            result = 0;
        } else {
            result = -1;
        }
    } else {
        result = -1;
    }

    FT_Done_FreeType(Text_Library);

    return result;
}

void Text_Exit(void) {
    for (int32_t i = GNW_TEXT_FONT_0; i < GNW_TEXT_FONT_COUNT; ++i) {
        Text_Fonts[i].glyphs.clear();
        Text_Fonts[i].pages.clear();
        Text_Fonts[i].page_index.clear();
    }
}

void Text_LoadFontTTF(int32_t n, FT_Library library, struct Font& font) {
    ResourceID id;

    switch (n) {
        case GNW_TEXT_FONT_1: {
            id = FONT_1;
        } break;

        case GNW_TEXT_FONT_2: {
            id = FONT_2;
        } break;

        case GNW_TEXT_FONT_5: {
            id = FONT_5;
        } break;

        default: {
            return;
        } break;
    }

    FT_Face font_face = nullptr;

    uint32_t file_size = ResourceManager_GetResourceSize(id);
    uint8_t* file_base = ResourceManager_ReadResource(id);

    if (file_base) {
        if (FT_New_Memory_Face(library, file_base, file_size, 0, &font_face) == FT_Err_Ok) {
            if (FT_Set_Pixel_Sizes(font_face, Text_FontMetas[n].height, Text_FontMetas[n].height) == FT_Err_Ok) {
                FT_Select_Charmap(font_face, FT_ENCODING_UNICODE);

                FT_ULong char_code;
                FT_UInt glyph_index;
                const FT_Size_Metrics* metrics = &font_face->size->metrics;

                font.ascender =
                    (metrics->y_ppem * metrics->ascender) / (metrics->ascender + std::abs(metrics->descender));
                font.max_width = 0;
                font.max_height = metrics->y_ppem;

                char_code = FT_Get_First_Char(font_face, &glyph_index);

                while (glyph_index) {
                    if (FT_Load_Glyph(font_face, glyph_index,
                                      FT_LOAD_DEFAULT | FT_LOAD_NO_BITMAP | FT_LOAD_NO_AUTOHINT) == FT_Err_Ok) {
                        const FT_GlyphSlot slot = font_face->glyph;
                        struct FontGlyph font_glyph = TEXT_DEFAULT_GLYPH;

                        if (FT_Render_Glyph(slot, FT_RENDER_MODE_MONO) == FT_Err_Ok) {
                            font_glyph.width = slot->bitmap.width;
                            font_glyph.height = slot->bitmap.rows;
                            font_glyph.ulx = slot->bitmap_left;
                            font_glyph.uly = font.ascender - slot->bitmap_top;
                            font_glyph.advance = slot->metrics.horiAdvance / TEXT_GLYPH_METRICS_SCALE;

                            font_glyph.pitch = slot->bitmap.pitch;
                            font_glyph.buffer = new (std::nothrow) uint8_t[slot->bitmap.pitch * slot->bitmap.rows];

                            if (font_glyph.buffer) {
                                buf_to_buf(slot->bitmap.buffer, slot->bitmap.pitch, slot->bitmap.rows,
                                           slot->bitmap.pitch, font_glyph.buffer, slot->bitmap.pitch);
                            }

                            font.max_width = std::max<int32_t>(font.max_width, font_glyph.width);
                            font.max_height = std::max<int32_t>(font.max_height, font_glyph.height);
                        }

                        Text_AddGlyph(font, char_code, font_glyph);
                    }

                    char_code = FT_Get_Next_Char(font_face, char_code, &glyph_index);
                }

                FT_Done_Face(font_face);

            } else {
                FT_Done_Face(font_face);
            }
        }

        delete[] file_base;
    }
}

int32_t Text_AddManager(FontMgrPtr mgr) {
    int32_t result;
    FontMgrPtr mgr_temp;

    result = -1;

    if (mgr) {
        if (Text_TotalManagers < TEXT_FONT_MANAGER_COUNT) {
            if (mgr->low_font_num < mgr->high_font_num) {
                int32_t k = mgr->low_font_num;

                while (!Text_FontExistsTTF(k, &mgr_temp)) {
                    k++;
                    if (k > mgr->high_font_num) {
                        memcpy(&Text_FontManagers[Text_TotalManagers], mgr, sizeof(FontMgr));
                        Text_TotalManagers++;
                        result = 0;
                        break;
                    }
                }
            }
        }
    }

    return result;
}

int32_t Text_RemoveManager(int32_t font_num) {
    FontMgrPtr mgr;
    int32_t result = -1;

    if (Text_FontExistsTTF(font_num, &mgr)) {
        int32_t i = 0;

        while (i < Text_TotalManagers &&
               (mgr != &Text_FontManagers[i] || (Text_CurrentFontIndex >= Text_FontManagers[i].low_font_num &&
                                                 Text_CurrentFontIndex <= Text_FontManagers[i].high_font_num))) {
            ++i;
        }

        if (i < Text_TotalManagers - 1) {
            memmove(&Text_FontManagers[i], &Text_FontManagers[i + 1],
                    sizeof(FontMgr) * (Text_TotalManagers - i) - sizeof(FontMgr));
            --Text_TotalManagers;
            result = 0;
        }
    }

    return result;
}

void Text_SetFontTTF(int32_t font_num) {
    if (font_num < GNW_TEXT_FONT_COUNT) {
        if (Text_Fonts[font_num].glyphs.size()) {
            Text_CurrentFont = &Text_Fonts[font_num];
        }
    }
}

int32_t Text_GetFont(void) { return Text_CurrentFontIndex; }

void Text_SetFont(int32_t font_num) {
    FontMgrPtr mgr;

    if (Text_FontExistsTTF(font_num, &mgr)) {
        Text_Blit = mgr->text_to_buf;
        Text_GetHeight = mgr->text_height;
        Text_GetWidth = mgr->text_width;
        Text_GetGlyphWidth = mgr->text_char_width;
        Text_GetMonospaceWidth = mgr->text_mono_width;
        Text_GetSpacing = mgr->text_spacing;
        Text_GetSize = mgr->text_size;

        Text_CurrentFontIndex = font_num;

        mgr->text_font(font_num);
    }
}

int32_t Text_FontExistsTTF(int32_t font_num, FontMgrPtr* mgr) {
    int32_t result;
    int32_t i = 0;

    while (i < Text_TotalManagers &&
           (font_num < Text_FontManagers[i].low_font_num || font_num > Text_FontManagers[i].high_font_num)) {
        ++i;
    }

    if (i < Text_TotalManagers) {
        *mgr = &Text_FontManagers[i];
        result = 1;
    } else {
        result = 0;
    }

    return result;
}

void Text_AddGlyph(struct Font& font, const Uint32 key, const struct FontGlyph& glyph) {
    const size_t page = key / TEXT_GLYPH_PAGE_SIZE;

    if (font.glyphs.empty()) {
        font.glyphs.push_back(TEXT_DEFAULT_GLYPH);
        font.pages.push_back({});
    }

    if (page >= font.page_index.size()) {
        font.page_index.resize(page + 1, 0);
    }

    if (font.page_index[page] == 0) {
        font.page_index[page] = static_cast<uint16_t>(font.pages.size());
        font.pages.push_back({});
    }

    font.pages[font.page_index[page]][key % TEXT_GLYPH_PAGE_SIZE] = static_cast<uint16_t>(font.glyphs.size());
    font.glyphs.push_back(glyph);
}

/* The glyph of the font for the code point, null if the font lacks it.
 */
const struct FontGlyph* Text_FindGlyph(const struct Font& font, const Uint32 key) {
    const size_t page = key / TEXT_GLYPH_PAGE_SIZE;
    const struct FontGlyph* result{nullptr};

    if (page < font.page_index.size()) {
        const uint16_t number = font.pages[font.page_index[page]][key % TEXT_GLYPH_PAGE_SIZE];

        if (number > 0) {
            result = &font.glyphs[number];
        }
    }

    return result;
}

/* The code point at the position of the text, U+FFFD for an ill-formed sequence. The position moves behind it. The text
 * has an end mark, so ICU gets no length.
 */
Uint32 Text_GetNextCodePoint(const char* const str, int32_t& position) {
    const auto data = reinterpret_cast<const uint8_t*>(str);
    UChar32 result;

    U8_NEXT_OR_FFFD(data, position, -1, result);

    return static_cast<Uint32>(result);
}

/* The glyph of the current font for the code point. A visible character that the font lacks draws as a question mark,
 * an invisible one as nothing.
 */
const struct FontGlyph& Text_GetGlyph(const Uint32 key) {
    const struct FontGlyph* result = Text_FindGlyph(*Text_CurrentFont, key);

    if (!result && !utf8_is_invisible(key)) {
#if !defined(NDEBUG)
        static std::set<Uint32> reported_keys;

        if (!reported_keys.contains(key)) {
            reported_keys.insert(key);

            SDL_Log("Text: font %i has no glyph for U+%04" SDL_PRIX32 ".",
                    static_cast<int32_t>(Text_CurrentFont - Text_Fonts), key);
        }
#endif

        result = Text_FindGlyph(*Text_CurrentFont, TEXT_REPLACEMENT_GLYPH);
    }

    return result ? *result : Text_CurrentFont->glyphs.front();
}

/* Whether every loaded font has a glyph for each code point of the text. An ill-formed sequence counts as U+FFFD.
 */
bool Text_HasGlyphs(const char* const text) {
    int32_t position{0};
    bool result{true};

    while (text[position]) {
        const Uint32 code_point = Text_GetNextCodePoint(text, position);

        for (const struct Font& font : Text_Fonts) {
            if (!font.glyphs.empty() && !Text_FindGlyph(font, code_point)) {
                result = false;
            }
        }
    }

    return result;
}

std::string Text_Format(const Message& message) { return ResourceManager_GetLanguages().Format(message); }

void Text_BlitTTF(uint8_t* buf, const char* str, int32_t swidth, int32_t fullw, int32_t color) {
    uint8_t* data;
    uint8_t* bstart;
    uint8_t* bnext;
    int32_t position = 0;

    bstart = buf;

    if (color & GNW_TEXT_OUTLINE) {
        color &= ~GNW_TEXT_OUTLINE;
        Text_Blit(&buf[fullw + 1], str, swidth, fullw, (color & (~GNW_TEXT_COLOR_MASK)) | Color_RGB2Color(0));
    }

    while (str[position]) {
        const struct FontGlyph& glyph = Text_GetGlyph(Text_GetNextCodePoint(str, position));
        const int32_t offset = fullw * glyph.uly + glyph.ulx;

        bnext = &buf[glyph.advance];

        if (glyph.width && glyph.height) {
            if ((intptr_t)(bnext - bstart) > swidth) {
                break;
            }

            for (int32_t h = 0; h < glyph.height; ++h) {
                uint8_t mask = 0x80;
                data = &glyph.buffer[glyph.pitch * h];

                for (int32_t w = 0; w < glyph.width; ++w, ++buf) {
                    if (!mask) {
                        mask = 0x80;
                        ++data;
                    }

                    if (mask & *data) {
                        buf[offset] = color;
                    }

                    mask >>= 1;
                }

                buf += fullw - glyph.width;
            }
        }

        buf = bnext;
    }

    if (color & GNW_TEXT_UNDERLINE) {
        const int32_t width = buf - bstart;
        buf = &bstart[fullw * (Text_GetHeight() - 1)];

        for (int32_t i = 0; i < width; i++) {
            buf[i] = color;
        }
    }
}

int32_t Text_GetHeightTTF(void) { return Text_CurrentFont->max_height; }

int32_t Text_GetWidthTTF(const char* str) {
    int32_t position = 0;
    int32_t width = 0;

    while (str[position]) {
        width += Text_GetGlyph(Text_GetNextCodePoint(str, position)).advance;
    }

    return width;
}

int32_t Text_GetGlyphWidthTTF(Uint32 glyph) {
    const struct FontGlyph& font_glyph = Text_GetGlyph(glyph);

    return font_glyph.advance;
}

int32_t Text_GetMonospaceWidthTTF(const char* str) {
    return static_cast<int32_t>(utf8_count_code_points(str)) * Text_CurrentFont->max_width;
}

int32_t Text_GetSpacingTTF(void) { return 0; }

int32_t Text_GetSizeTTF(const char* str) { return Text_GetWidth(str) * Text_GetHeight(); }

std::vector<std::string> Text_SplitText(const char* text, int32_t max_row_count, int32_t width) {
    return TextWrap_SplitText(text, ResourceManager_GetLanguages().GetLanguage(), max_row_count, width,
                              Text_GetGlyphWidth);
}

void Text_TextBox(uint8_t* buffer, uint16_t length, const char* text, int32_t ulx, int32_t uly, int32_t width,
                  int32_t height, int32_t color, bool horizontal_align, bool vertical_align) {
    int32_t font_height = Text_GetHeight();

    if (color & GNW_TEXT_OUTLINE) {
        ++font_height;
    }

    const std::vector<std::string> rows = Text_SplitText(text, height / font_height, width);

    if (vertical_align) {
        uly += ((height + 1) - (font_height * static_cast<int32_t>(rows.size()))) / 2;
    }

    for (const std::string& row : rows) {
        int32_t offset{0};

        if (horizontal_align) {
            offset = (width - std::min(Text_GetWidth(row.c_str()) + 1, width)) / 2;
        }

        Text_Blit(&buffer[uly * length + ulx + offset], row.c_str(), width, length, color);

        uly += font_height;
    }
}

void Text_TextBox(WindowInfo* window, const char* text, int32_t ulx, int32_t uly, int32_t width, int32_t height,
                  bool horizontal_align, bool vertical_align, FontColor color) {
    const int32_t font_height = Text_GetHeight() + 1;
    const std::vector<std::string> rows = Text_SplitText(text, height / font_height, width);

    if (vertical_align) {
        uly += ((height + 1) - (font_height * static_cast<int32_t>(rows.size()))) / 2;
    }

    for (const std::string& row : rows) {
        Text_TextLine(window, row.c_str(), ulx, uly, width, horizontal_align, color);

        uly += font_height;
    }
}

void Text_TextLine(WindowInfo* window, const char* str, int32_t ulx, int32_t uly, int32_t swidth, bool horizontal_align,
                   FontColor color) {
    const int32_t text_width = Text_GetWidth(str) + 1;
    const int32_t text_height = Text_GetHeight() + 1;

    if (horizontal_align) {
        int32_t spacing = (swidth - text_width) / 2;

        if (spacing > 0) {
            ulx += spacing;
        }
    }

    const int32_t buffer_size = text_width * text_height;
    uint8_t* buffer = new (std::nothrow) uint8_t[buffer_size];
    memset(buffer, Color_RGB2Color(0), buffer_size);

    Text_Blit(buffer, str, swidth, text_width, color.base);

    for (int32_t y = text_height - 2; y >= 0; --y) {
        for (int32_t x = 0; x < text_width; ++x) {
            if (buffer[text_width * y + x] == color.base) {
                if (buffer[text_width * (y + 1) + x + 1] == color.base) {
                    buffer[text_width * (y + 1) + x + 1] = color.outline;

                } else {
                    buffer[text_width * (y + 1) + x + 1] = color.shadow;
                }
            }
        }
    }

    trans_buf_to_buf(buffer, text_width, text_height, text_width, &window->buffer[ulx + window->width * uly],
                     window->width);

    delete[] buffer;
}

int32_t Text_Label(WindowInfo* window, const char* text, int32_t ulx, int32_t uly, int32_t width, int32_t height,
                   int32_t limit) {
    const int32_t text_width = Text_GetWidth(text) + 1;
    const int32_t text_ulx = std::min(ulx + std::max((width - text_width) / 2, 0), limit - text_width);

    Text_TextBox(window, text, text_ulx, uly, text_width, height);

    return text_ulx;
}

void Text_TypeWriter_TextBox(WindowInfo* window, const char* text, int32_t ulx, int32_t uly, int32_t width,
                             int32_t alignment) {
    int32_t width_text;
    size_t text_position;
    uint32_t character_count;
    uint64_t initial_time_stamp;
    uint64_t time_stamp;

    width_text = Text_GetWidth(text);

    if (alignment == 1 && width_text < width) {
        ulx += width - width_text;
    } else if (alignment == 2 && width_text < width) {
        ulx += (width - width_text) / 2;
    }

    text_position = 0;
    character_count = 0;
    initial_time_stamp = timer_get();
    time_stamp = timer_get();

    if (Text_TypeWriter_CharacterTimeMs > 0) {
        ResourceManager_GetSoundManager().PlaySfx(MBUTT0);
    }

    while (text[text_position] && width > 0) {
        const size_t next_position = utf8_next_char_offset(text, text_position);
        const std::string character(&text[text_position], next_position - text_position);
        Rect bounds;
        int32_t character_width;

        Text_TextLine(window, character.c_str(), ulx, uly, width, false, Fonts_BrightSilverColor);

        character_width = Text_GetWidth(character.c_str());
        width -= character_width;

        bounds.ulx = ulx;
        bounds.uly = uly;
        bounds.lrx = ulx + character_width;
        bounds.lry = uly + Text_GetHeight();

        ulx += character_width;
        text_position = next_position;
        ++character_count;

        win_draw_rect(window->id, &bounds);

        if (Text_TypeWriter_CharacterTimeMs > 0) {
            if (timer_elapsed_time(time_stamp) >= Text_TypeWriter_BeepTimeMs) {
                ResourceManager_GetSoundManager().PlaySfx(MBUTT0);
                time_stamp = timer_get();
            }

            for (;;) {
                if (timer_elapsed_time(initial_time_stamp) >= (Text_TypeWriter_CharacterTimeMs * character_count)) {
                    break;
                }

                if (get_input() != -1) {
                    Text_TypeWriter_CharacterTimeMs = 0;
                }
            }
        }
    }
}

void Text_TypeWriter_TextBoxMultiLineWrapText(WindowInfo* window, const char* text, int32_t ulx, int32_t uly,
                                              int32_t width, int32_t height, int32_t alignment) {
    const int32_t font_height = Text_GetHeight() + 1;
    const std::vector<std::string> rows = Text_SplitText(text, height / font_height, width);

    uly += (height + 1 - static_cast<int32_t>(rows.size()) * font_height) / 2;

    for (const std::string& row : rows) {
        Text_TypeWriter_TextBox(window, row.c_str(), ulx, uly, width, alignment);

        uly += font_height;
    }
}

bool Text_FitBounds(Rect* output, Rect* bounds1, Rect* bounds2) {
    if (bounds1->ulx <= bounds2->ulx) {
        output->ulx = bounds2->ulx;

    } else {
        output->ulx = bounds1->ulx;
    }
    if (bounds1->uly <= bounds2->uly) {
        output->uly = bounds2->uly;

    } else {
        output->uly = bounds1->uly;
    }

    if (bounds1->lrx >= bounds2->lrx) {
        output->lrx = bounds2->lrx;

    } else {
        output->lrx = bounds1->lrx;
    }

    if (bounds1->lry >= bounds2->lry) {
        output->lry = bounds2->lry;

    } else {
        output->lry = bounds1->lry;
    }

    return output->lrx > output->ulx && output->lry > output->uly;
}

bool Text_IsFitting(Rect* bounds1, Rect* bounds2) {
    return bounds1->ulx <= bounds2->ulx && bounds1->lrx >= bounds2->lrx && bounds1->uly <= bounds2->uly &&
           bounds1->lry >= bounds2->lry;
}

void Text_AutofitTextBox(uint8_t* buffer, uint16_t pitch, const char* text, Rect* text_area, Rect* draw_area,
                         int32_t color, bool horizontal_align) {
    Rect render_area;

    if (Text_FitBounds(&render_area, text_area, draw_area)) {
        if (Text_IsFitting(&render_area, text_area)) {
            Text_TextBox(buffer, pitch, text, text_area->ulx, text_area->uly, text_area->lrx - text_area->ulx,
                         text_area->lry - text_area->uly, color, horizontal_align);

        } else {
            int32_t render_width;
            int32_t render_height;
            int32_t text_width;
            int32_t text_height;
            uint8_t* text_buffer;
            uint8_t* target_buffer;

            render_width = render_area.lrx - render_area.ulx;
            render_height = render_area.lry - render_area.uly;
            text_width = text_area->lrx - text_area->ulx;
            text_height = text_area->lry - text_area->uly;

            text_buffer = new (std::nothrow) uint8_t[text_width * text_height];
            buffer = &buffer[pitch * render_area.uly + render_area.ulx];
            target_buffer =
                &text_buffer[(render_area.uly - text_area->uly) * text_width + (render_area.ulx - text_area->ulx)];

            buf_to_buf(buffer, render_width, render_height, pitch, target_buffer, text_width);

            Text_TextBox(text_buffer, text_width, text, 0, 0, text_width, text_height, color, horizontal_align);

            buf_to_buf(target_buffer, render_width, render_height, text_width, buffer, pitch);

            delete[] text_buffer;
        }
    }
}

size_t Text_AppendUtf8(char* const dst, const char* const src, const size_t dst_bytes) noexcept {
    SDL_assert(dst);
    SDL_assert(src);

    if (!dst || !src || dst_bytes == 0) {
        return 0;
    }

    const size_t length = SDL_strnlen(dst, dst_bytes);

    if (length + 1 >= dst_bytes) {
        return length;
    }

    return length + SDL_utf8strlcpy(&dst[length], src, dst_bytes - length);
}
