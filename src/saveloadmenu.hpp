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

#ifndef SAVELOADMENU_HPP
#define SAVELOADMENU_HPP

#include <cstdint>
#include <string>

#include "mission.hpp"
#include "saveload.hpp"

extern const char* SaveLoadMenu_TutorialTitles[];
extern const char* SaveLoadMenu_ScenarioTitles[];
extern const char* SaveLoadMenu_CampaignTitles[];

extern int32_t SaveLoadMenu_SaveSlot;
extern uint8_t SaveLoadMenu_GameState;

/* Save slots are numbered from one and presented a page at a time.
 *
 * SaveLoadMenu_SaveSlotLimit is the first slot of the last page, not the last slot, so the highest
 * slot a player can reach is a full page beyond it. Anything validating a slot number wants
 * SaveLoadMenu_LastSaveSlot.
 */
inline constexpr int32_t SaveLoadMenu_SaveSlotsPerPage = 10;
inline constexpr int32_t SaveLoadMenu_FirstSaveSlot = 1;
inline constexpr int32_t SaveLoadMenu_SaveSlotLimit = 991;
inline constexpr int32_t SaveLoadMenu_LastSaveSlot = SaveLoadMenu_SaveSlotLimit + SaveLoadMenu_SaveSlotsPerPage - 1;

void SaveLoadMenu_CreateBackup(const char* file_name);
int32_t SaveLoadMenu_MenuLoop(const MissionCategory mission_category, const bool is_saving_allowed);
void SaveLoadMenu_Save(const std::string& file_name, const std::string& save_name, bool play_voice,
                       bool is_auto_save = false);

#endif /* SAVELOADMENU_HPP */
