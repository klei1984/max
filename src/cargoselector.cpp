/* Copyright (c) 2022 M.A.X. Port Team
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

#include "cargoselector.hpp"

#include "cargomenu.hpp"
#include "game_manager.hpp"
#include "reportstats.hpp"
#include "text.hpp"
#include "unit.hpp"
#include "units_manager.hpp"

static Message CargoSelector_GetMessage(const ResourceID unit_type, const uint16_t serial, const int32_t storage,
                                        const int32_t cargo);

/* What the list says about a unit: its type with its number among them, and what its storage holds.
 */
Message CargoSelector_GetMessage(const ResourceID unit_type, const uint16_t serial, const int32_t storage,
                                 const int32_t cargo) {
    const MessageUnit unit{ResourceManager_GetUnit(unit_type).GetId(), serial, 0, ""};
    Message result = Message(Message_TextKey).AddUnit("text", unit);

    if (storage > 0) {
        if (cargo == 0) {
            result = Message(0x64fd).AddUnit("unit", unit);

        } else if (cargo >= storage) {
            result = Message(0xed1b).AddUnit("unit", unit);

        } else if (unit_type == FUELTRCK) {
            result = Message(0x2683).AddUnit("unit", unit).AddInteger("amount", cargo);

        } else if (unit_type == GOLDTRCK) {
            result = Message(0x0dfd).AddUnit("unit", unit).AddInteger("amount", cargo);

        } else {
            result = Message(0xb0e8).AddUnit("unit", unit).AddInteger("amount", cargo);
        }
    }

    return result;
}

CargoSelector::CargoSelector(Window* window, WindowInfo* window_info, SmartObjectArray<ResourceID> unit_types,
                             SmartObjectArray<uint16_t> cargos, uint16_t team, int32_t key_code,
                             Button* button_scroll_up, Button* button_scroll_down)
    : UnitTypeSelector(window, window_info, unit_types, team, key_code, button_scroll_up, button_scroll_down),
      cargos(cargos),
      cargomenu(window) {}

CargoSelector::~CargoSelector() {}

void CargoSelector::Add(ResourceID unit_type, int64_t position) {
    uint16_t value;

    if (unit_types.GetCount() < position) {
        position = unit_types.GetCount();
    }

    value = 0;
    cargos.Insert(&value, position);

    UnitTypeSelector::Add(unit_type, position);
}

void CargoSelector::RemoveLast() {
    if (unit_types.GetCount()) {
        cargos.Remove(page_max_index);
        UnitTypeSelector::RemoveLast();
    }
}

void CargoSelector::Draw() {
    int32_t width;
    uint16_t serial;
    int32_t storage;
    int32_t cargo;

    width = window_info.window.lrx - window_info.window.ulx;

    buf_to_buf(&image->transparent_color, image->width, image->height, image->width, window_info.buffer,
               window_info.width);

    for (int32_t i = 0; i < max_item_count && (page_min_index + i) < unit_types.GetCount(); ++i) {
        ResourceID unit_type;

        unit_type = *unit_types[page_min_index + i];

        ReportStats_DrawListItemIcon(window_info.buffer, window_info.width, unit_type, GameManager_PlayerTeam, 16,
                                     32 * i + 16);

        serial = 1;

        for (int32_t j = 0; j < (page_min_index + i); ++j) {
            if (unit_type == *unit_types[j]) {
                ++serial;
            }
        }

        storage = dynamic_cast<CargoMenu*>(window)->GetCurrentUnitValues(unit_type)->GetAttribute(ATTRIB_STORAGE);
        cargo = *cargos[page_min_index + i];

        const std::string text = Text_Format(CargoSelector_GetMessage(unit_type, serial, storage, cargo));

        Text_SetFont(GNW_TEXT_FONT_5);

        Text_TextBox(window_info.buffer, window_info.width, text.c_str(), 32, 32 * i, width - 32, 32, 0xA2, false);
    }

    if (page_max_index >= page_min_index && page_max_index < max_item_count + page_min_index) {
        const Unit& unit = ResourceManager_GetUnit(*unit_types[page_max_index]);
        int32_t height = 32 * (page_max_index - page_min_index);

        GameManager_DrawUnitSelector(window_info.buffer, window_info.width, 0, height, 0, height, 32, height + 32,
                                     unit.GetFlags() & BUILDING ? 0x40000 : 0x20000, unit.GetFlags() & BUILDING, true);
    }

    if (page_min_index > 0) {
        button_scroll_up->Enable();
    } else {
        button_scroll_up->Disable();
    }

    if ((page_min_index + max_item_count) < unit_types->GetCount()) {
        button_scroll_down->Enable();
    } else {
        button_scroll_down->Disable();
    }

    win_draw_rect(window_info.id, &window_info.window);
}
