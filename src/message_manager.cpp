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

#include "message_manager.hpp"

#include <algorithm>
#include <vector>

#include "color.h"
#include "dialogmenu.hpp"
#include "game_manager.hpp"
#include "language.hpp"
#include "resource_manager.hpp"
#include "text.hpp"
#include "textwrap.hpp"
#include "window_manager.hpp"
#include "world.hpp"

static_assert(sizeof(Point) == 4, "It is expected that Point is exactly 2+2 bytes int32_t.");
static_assert(sizeof(bool) == 1, "It is expected that bool is exactly 1 byte int8_t.");

#define MESSAGE_MANAGER_MAX_COUNT 50
#define MESSAGE_MANAGER_BOX_MARGIN 10

static std::vector<std::string> MessageManager_MessageRows;
int16_t MessageManager_MessageBox_Width;
int16_t MessageManager_MessageBox_Height;
ColorIndex* MessageManager_MessageBox_BgColor;
bool MessageManager_MessageBox_IsActive;

ColorIndex** MessageManager_MessageBox_BgColorArray[] = {
    &ResourceManager_DarkeningColorIndexTable,          // MESSAGE_BOX_INFO
    &ResourceManager_MessageBoxNoticeColorIndexTable,   // MESSAGE_BOX_NOTICE
    &ResourceManager_MessageBoxWarningColorIndexTable,  // MESSAGE_BOX_WARNING
};

static_assert(std::size(MessageManager_MessageBox_BgColorArray) == MESSAGE_BOX_STYLE_COUNT,
              "Every MessageBoxStyle needs a background color table.");

SmartList<MessageLogEntry> MessageManager_TeamMessageLog[PLAYER_TEAM_MAX - 1];

static void MessageManager_LogMessage(MessageLogEntry* const entry);
static void MessageManager_WrapText(const std::string& text, int32_t width, int32_t height);

/* Splits a text into the rows of the message box, which gets as large as they need, up to the given size.
 */
void MessageManager_WrapText(const std::string& text, const int32_t width, const int32_t height) {
    const int32_t text_width = width - 2 * MESSAGE_MANAGER_BOX_MARGIN;
    const int32_t text_height = height - 2 * MESSAGE_MANAGER_BOX_MARGIN;
    int32_t row_width{0};

    MessageManager_MessageRows = TextWrap_SplitText(text.c_str(), ResourceManager_GetLanguages().GetLanguage(),
                                                    text_height / Text_GetHeight(), text_width, Text_GetGlyphWidth);

    for (const std::string& row : MessageManager_MessageRows) {
        row_width = std::max(row_width, Text_GetWidth(row.c_str()));
    }

    MessageManager_MessageBox_Width = std::min(row_width, text_width) + 2 * MESSAGE_MANAGER_BOX_MARGIN;
    MessageManager_MessageBox_Height =
        MessageManager_MessageRows.size() * Text_GetHeight() + 2 * MESSAGE_MANAGER_BOX_MARGIN;
}

void MessageManager_BuildMessageBoxColorTables(const World* world) {
    uint8_t r_level, g_level, b_level, factor;

    SDL_assert(world != nullptr);

    world->GetMessageBoxWarningTintParameters(r_level, g_level, b_level, factor);
    Color_GenerateIntensityTable3(WindowManager_ColorPalette, r_level, g_level, b_level, factor,
                                  ResourceManager_MessageBoxWarningColorIndexTable);

    world->GetMessageBoxNoticeTintParameters(r_level, g_level, b_level);
    Color_GenerateIntensityTable2(WindowManager_ColorPalette, r_level, g_level, b_level,
                                  ResourceManager_MessageBoxNoticeColorIndexTable);
}

/* Adds an entry to the log of the player, which holds a limited number of them.
 */
void MessageManager_LogMessage(MessageLogEntry* const entry) {
    SmartList<MessageLogEntry>& log = MessageManager_TeamMessageLog[GameManager_PlayerTeam];

    log.PushBack(*entry);

    if (log.GetCount() > MESSAGE_MANAGER_MAX_COUNT) {
        log.Remove(*log.Begin());
    }
}

void MessageManager_AddMessage(const Message& message, ResourceID id) {
    MessageManager_LogMessage(new (std::nothrow) MessageLogEntry(message, id));
}

void MessageManager_AddMessage(const char* text, ResourceID id) { MessageManager_AddMessage(Message(text), id); }

void MessageManager_DrawMessage(const Message& message, const MessageBoxStyle style, UnitInfo* unit, Point point) {
    MessageManager_LogMessage(new (std::nothrow) MessageLogEntry(message, unit, point));
    MessageManager_DrawMessage(message, style, MESSAGE_BOX_MODELESS);
}

void MessageManager_DrawMessage(const char* text, const MessageBoxStyle style, UnitInfo* unit, Point point) {
    if (text[0] != '\0') {
        MessageManager_DrawMessage(Message(text), style, unit, point);
    }
}

void MessageManager_DrawMessage(const char* text, const MessageBoxStyle style, const MessageBoxMode mode,
                                bool center_align_text, bool save_to_log) {
    if (text) {
        MessageManager_DrawMessage(Message(text), style, mode, center_align_text, save_to_log);
    }
}

void MessageManager_DrawMessage(const Message& message, const MessageBoxStyle style, const MessageBoxMode mode,
                                bool center_align_text, bool save_to_log) {
    const std::string text = Text_Format(message);

    if (!text.empty()) {
        if (mode == MESSAGE_BOX_MODAL) {
            DialogMenu dialog(text.c_str(), center_align_text);
            dialog.Run();
        } else {
            WindowInfo* window_message_box;
            WindowInfo* window_main_map;
            int32_t width;
            int32_t height;
            int32_t offset_x;
            int32_t offset_y;
            Rect bounds;

            if (MessageManager_MessageBox_IsActive) {
                MessageManager_ClearMessageBox();
            }

            if (save_to_log) {
                MessageManager_AddMessage(message, I_CMPLX);
            }

            Text_SetFont(GNW_TEXT_FONT_5);
            window_main_map = WindowManager_GetWindow(WINDOW_MAIN_MAP);

            offset_x = 0;
            offset_y = 10;
            width = window_main_map->window.lrx - window_main_map->window.ulx - offset_x;
            height = window_main_map->window.lry - window_main_map->window.uly - offset_y;

            MessageManager_WrapText(text, width, height);

            window_message_box = WindowManager_GetWindow(WINDOW_MESSAGE_BOX);

            window_message_box->window.ulx = window_main_map->window.ulx + offset_x;
            window_message_box->window.uly = window_main_map->window.uly + offset_y;
            window_message_box->window.lrx = window_message_box->window.ulx + MessageManager_MessageBox_Width;
            window_message_box->window.lry = window_message_box->window.uly + MessageManager_MessageBox_Height;

            window_message_box->buffer = &window_main_map->buffer[offset_x + window_message_box->width * offset_y];

            MessageManager_MessageBox_BgColor = *MessageManager_MessageBox_BgColorArray[style];
            MessageManager_MessageBox_IsActive = true;

            GameManager_GetScaledMessageBoxBounds(&bounds);
            GameManager_AddDrawBounds(&bounds);
        }
    }
}

void MessageManager_DrawMessageBox() {
    WindowInfo* window;
    uint8_t* buffer;
    int32_t height;
    int32_t fullw;
    int32_t row;

    window = WindowManager_GetWindow(WINDOW_MESSAGE_BOX);

    for (height = MessageManager_MessageBox_Height, fullw = 0; height > 0; --height, fullw += window->width) {
        for (row = 0; row < MessageManager_MessageBox_Width; ++row) {
            window->buffer[row + fullw] = MessageManager_MessageBox_BgColor[window->buffer[row + fullw]];
        }
    }

    Text_SetFont(GNW_TEXT_FONT_5);

    buffer = &window->buffer[MESSAGE_MANAGER_BOX_MARGIN * window->width + MESSAGE_MANAGER_BOX_MARGIN];

    for (const std::string& text : MessageManager_MessageRows) {
        Text_Blit(buffer, text.c_str(), MessageManager_MessageBox_Width - 2 * MESSAGE_MANAGER_BOX_MARGIN, window->width,
                  GNW_TEXT_OUTLINE | 0xFF);

        buffer += Text_GetHeight() * window->width;
    }
}

void MessageManager_ClearMessageBox() {
    WindowInfo* window;
    Rect bounds;

    GameManager_GetScaledMessageBoxBounds(&bounds);
    GameManager_AddDrawBounds(&bounds);

    window = WindowManager_GetWindow(WINDOW_MESSAGE_BOX);

    window->window.ulx = -1;
    window->window.uly = -1;
    window->window.lrx = -1;
    window->window.lry = -1;

    MessageManager_MessageBox_IsActive = false;
}

void MessageManager_LoadMessageLogs(SmartFileReader& file) {
    for (int32_t i = 0; i < PLAYER_TEAM_MAX - 1; ++i) {
        MessageManager_TeamMessageLog[i].Clear();

        for (int64_t count = file.ReadObjectCount(); count > 0; --count) {
            MessageManager_TeamMessageLog[i].PushBack(
                *dynamic_cast<MessageLogEntry*>(new (std::nothrow) MessageLogEntry(file)));
        }
    }
}

void MessageManager_SaveMessageLogs(SmartFileWriter& file) {
    for (int32_t i = 0; i < PLAYER_TEAM_MAX - 1; ++i) {
        file.WriteObjectCount(MessageManager_TeamMessageLog[i].GetCount());

        for (auto it = MessageManager_TeamMessageLog[i].Begin(), it_end = MessageManager_TeamMessageLog[i].End();
             it != it_end; ++it) {
            (*it).FileSave(file);
        }
    }
}

void MessageManager_ClearMessageLogs() {
    for (int32_t i = 0; i < PLAYER_TEAM_MAX - 1; ++i) {
        MessageManager_TeamMessageLog[i].Clear();
    }
}

MessageLogEntry::MessageLogEntry(SmartFileReader& file) : message(file) {
    unit = dynamic_cast<UnitInfo*>(file.ReadObject());
    file.Read(point);
    file.Read(is_alert_message);
    file.Read(id);
}

MessageLogEntry::MessageLogEntry(const Message& message, ResourceID id)
    : id(id), message(message), is_alert_message(false) {}

MessageLogEntry::MessageLogEntry(const Message& message, UnitInfo* unit, Point point)
    : id(INVALID_ID), message(message), unit(unit), point(point), is_alert_message(true) {}

void MessageLogEntry::FileSave(SmartFileWriter& file) {
    message.FileSave(file);
    file.WriteObject(&*unit);
    file.Write(point);
    file.Write(is_alert_message);
    file.Write(id);
}

std::string MessageLogEntry::GetText() const { return Text_Format(message); }

void MessageLogEntry::Select() {
    MessageManager_DrawMessage(message, MESSAGE_BOX_INFO, MESSAGE_BOX_MODELESS);

    if (is_alert_message) {
        if (unit != nullptr && unit->hits > 0 && unit->IsVisibleToTeam(GameManager_PlayerTeam)) {
            GameManager_MenuUnitSelect(&*unit);
        } else {
            GameManager_UpdateMainMapView(MAP_VIEW_CENTER, point.x, point.y);
        }
    }
}

UnitInfo* MessageLogEntry::GetUnit() const { return unit.Get(); }

Point MessageLogEntry::GetPosition() const { return point; }

ResourceID MessageLogEntry::GetIcon() const { return id; }
