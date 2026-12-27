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

#include "moviesubtitle.hpp"

#include <SDL3/SDL.h>

#include <algorithm>
#include <nlohmann/json.hpp>
#include <stdexcept>

#include "gnw.h"
#include "grbuf.h"
#include "language.hpp"
#include "settings.hpp"
#include "text.h"
#include "textwrap.hpp"

using json = nlohmann::json;

static constexpr float SUBTITLE_VERTICAL_POSITION = 0.90f;
static constexpr int32_t SUBTITLE_BOTTOM_PADDING = 16;
static constexpr int32_t SUBTITLE_OUTLINE_PADDING = 2;

// Palette indices used for intermediate INDEX8 rendering
static constexpr uint8_t SUBTITLE_INDEX_TEXT = 0x02;
static constexpr uint8_t SUBTITLE_INDEX_OUTLINE = 0x01;
static constexpr uint8_t SUBTITLE_INDEX_TRANSPARENT = 0x00;

// RGBA colors for final subtitle rendering (ARGB format: 0xAARRGGBB)
static constexpr uint32_t SUBTITLE_RGBA_TEXT = 0xFFFFFFFF;         // White text, fully opaque
static constexpr uint32_t SUBTITLE_RGBA_OUTLINE = 0xFF000000;      // Black outline, fully opaque
static constexpr uint32_t SUBTITLE_RGBA_TRANSPARENT = 0x00000000;  // Transparent

MovieSubtitle::MovieSubtitle() {}

MovieSubtitle::~MovieSubtitle() { ClearCache(); }

bool MovieSubtitle::LoadFromResource(ResourceID resource_id) {
    m_captions.clear();

    try {
        const json movie = json::parse(ResourceManager_ReadEncodedResource(resource_id));
        const json& tracks = movie.at("tracks");
        const std::string place = "subtitle/" + movie.at("id").get<std::string>() + "/captions/";
        const Language* const language = ResourceManager_GetLanguages().FindLanguage(place + "0");

        if (!language) {
            throw std::runtime_error("no language has captions");
        }

        const std::string track = Language_GetSubtag(language->GetTag());
        size_t index{0};

        m_language = language->GetTag();

        for (const json& cue : tracks.at(tracks.contains(track) ? track : "en")) {
            const std::string* const text = language->FindText(place + std::to_string(index));
            CaptionEntry caption;

            caption.start_frame = cue.at("start").get<int32_t>();
            caption.end_frame = cue.at("end").get<int32_t>();
            caption.caption = text ? *text : std::string();

            if (caption.start_frame >= caption.end_frame) {
                SDL_Log("MovieSubtitle: Skipping cue %d with start >= end (start=%d, end=%d).",
                        static_cast<int32_t>(index), caption.start_frame, caption.end_frame);

            } else {
                m_captions.push_back(std::move(caption));
            }

            ++index;
        }

        std::sort(m_captions.begin(), m_captions.end(),
                  [](const CaptionEntry& a, const CaptionEntry& b) { return a.start_frame < b.start_frame; });

    } catch (const std::exception& e) {
        SDL_Log("MovieSubtitle: Error loading subtitles: %s.", e.what());
    }

    m_loaded = !m_captions.empty();
    m_current_index = -1;

    return m_loaded;
}

const std::string* MovieSubtitle::GetSubtitleForFrame(int32_t frame) const {
    if (!m_loaded || m_captions.empty()) {
        return nullptr;
    }

    auto it = std::upper_bound(m_captions.begin(), m_captions.end(), frame,
                               [](int32_t f, const CaptionEntry& entry) { return f < entry.start_frame; });

    if (it != m_captions.begin()) {
        --it;
        if (frame >= it->start_frame && frame < it->end_frame) {
            return &it->caption;
        }
    }

    return nullptr;
}

void MovieSubtitle::ClearCache() {
    m_cache_buffer.reset();
    m_cached_text.clear();
    m_cache_width = 0;
    m_cache_height = 0;
}

void MovieSubtitle::RenderTextToCache(const std::string& text, int32_t max_width) {
    const int32_t old_font = Text_GetFont();

    Text_SetFont(GNW_TEXT_FONT_5);

    const int32_t text_width = Text_GetWidth(text.c_str());
    const int32_t text_height = Text_GetHeight();
    const int32_t split_threshold = max_width / 2;  // Split if text exceeds 50% of buffer width

    // Check if we need to split into two lines
    std::string line1;
    std::string line2;
    int32_t line1_width;
    int32_t line2_width;
    int32_t num_lines;

    if (text_width > split_threshold && TextWrap_SplitInTwo(text, m_language, Text_GetGlyphWidth, line1, line2)) {
        line1_width = Text_GetWidth(line1.c_str());
        line2_width = Text_GetWidth(line2.c_str());
        num_lines = 2;

    } else {
        line1 = text;
        line1_width = text_width;
        line2_width = 0;
        num_lines = 1;
    }

    const int32_t render_width = std::max(line1_width, line2_width);

    m_cache_width = render_width + SUBTITLE_OUTLINE_PADDING * 2;
    m_cache_height = text_height * num_lines + SUBTITLE_OUTLINE_PADDING * 2;

    // First render to indexed buffer using distinct indices
    const size_t index8_size = m_cache_width * m_cache_height;
    auto index8_buffer = std::make_unique<uint8_t[]>(index8_size);

    memset(index8_buffer.get(), SUBTITLE_INDEX_TRANSPARENT, index8_size);

    static const int32_t offsets[][2] = {{-1, -1}, {0, -1}, {1, -1}, {-1, 0}, {1, 0}, {-1, 1}, {0, 1}, {1, 1}};

    // Render first line centered
    const int32_t line1_x_offset = (render_width - line1_width) / 2;
    uint8_t* buf_line1 = index8_buffer.get() + SUBTITLE_OUTLINE_PADDING * m_cache_width + SUBTITLE_OUTLINE_PADDING;

    for (const auto& offset : offsets) {
        uint8_t* outline_buf = buf_line1 + offset[1] * m_cache_width + offset[0] + line1_x_offset;

        Text_Blit(outline_buf, line1.c_str(), line1_width, m_cache_width, SUBTITLE_INDEX_OUTLINE);
    }

    Text_Blit(buf_line1 + line1_x_offset, line1.c_str(), line1_width, m_cache_width, SUBTITLE_INDEX_TEXT);

    // Render second line if present, centered
    if (num_lines == 2) {
        const int32_t line2_x_offset = (render_width - line2_width) / 2;
        uint8_t* buf_line2 = buf_line1 + text_height * m_cache_width;

        for (const auto& offset : offsets) {
            uint8_t* outline_buf = buf_line2 + offset[1] * m_cache_width + offset[0] + line2_x_offset;

            Text_Blit(outline_buf, line2.c_str(), line2_width, m_cache_width, SUBTITLE_INDEX_OUTLINE);
        }

        Text_Blit(buf_line2 + line2_x_offset, line2.c_str(), line2_width, m_cache_width, SUBTITLE_INDEX_TEXT);
    }

    // Convert indexed to RGBA using configurable colors from settings
    m_cache_buffer = std::make_unique<uint32_t[]>(index8_size);

    const auto& settings = ResourceManager_GetSettings();
    const uint32_t rgba_text =
        static_cast<uint32_t>(settings->GetNumericValue("subtitle_text_color", SUBTITLE_RGBA_TEXT));
    const uint32_t rgba_outline =
        static_cast<uint32_t>(settings->GetNumericValue("subtitle_outline_color", SUBTITLE_RGBA_OUTLINE));
    const uint32_t rgba_transparent =
        static_cast<uint32_t>(settings->GetNumericValue("subtitle_bg_color", SUBTITLE_RGBA_TRANSPARENT));

    for (size_t i = 0; i < index8_size; ++i) {
        switch (index8_buffer[i]) {
            case SUBTITLE_INDEX_TEXT:
                m_cache_buffer[i] = rgba_text;
                break;
            case SUBTITLE_INDEX_OUTLINE:
                m_cache_buffer[i] = rgba_outline;
                break;
            default:
                m_cache_buffer[i] = rgba_transparent;
                break;
        }
    }

    m_cached_text = text;

    Text_SetFont(old_font);
}

bool MovieSubtitle::RenderSubtitle(int32_t buffer_width, int32_t buffer_height, int32_t frame) {
    const std::string* text = GetSubtitleForFrame(frame);

    if (!text || text->empty()) {
        // No subtitle for this frame - clear cache
        if (!m_cached_text.empty()) {
            ClearCache();
        }

        return false;
    }

    if (*text != m_cached_text) {
        RenderTextToCache(*text, buffer_width);
    }

    if (!m_cache_buffer || m_cache_width == 0 || m_cache_height == 0) {
        return false;
    }

    int32_t dst_x = (buffer_width - m_cache_width) / 2;
    int32_t dst_y = static_cast<int32_t>(buffer_height * SUBTITLE_VERTICAL_POSITION) - m_cache_height / 2;

    if (dst_y + m_cache_height > buffer_height - SUBTITLE_BOTTOM_PADDING) {
        dst_y = buffer_height - SUBTITLE_BOTTOM_PADDING - m_cache_height;
    }

    if (dst_x < 0) {
        dst_x = 0;
    }
    if (dst_y < 0) {
        dst_y = 0;
    }

    const int32_t copy_width = std::min(m_cache_width, buffer_width - dst_x);
    const int32_t copy_height = std::min(m_cache_height, buffer_height - dst_y);

    if (copy_width <= 0 || copy_height <= 0) {
        return false;
    }

    // Store computed destination for caller to use with Svga_BlitRGBA
    m_dst_x = dst_x;
    m_dst_y = dst_y;
    m_copy_width = copy_width;
    m_copy_height = copy_height;

    return true;
}
