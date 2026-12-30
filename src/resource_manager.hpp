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

#ifndef RESOURCE_MANAGER_HPP
#define RESOURCE_MANAGER_HPP

#include <cstdio>
#include <filesystem>
#include <string>
#include <vector>

#include "attributes.hpp"
#include "clans.hpp"
#include "enums.hpp"
#include "gnw.h"
#include "point.hpp"
#include "resourcetable.hpp"
#include "units.hpp"

class Languages;
class MissionManager;
class PathsManager;
class Settings;
class SoundManager;
class World;

struct __attribute__((packed)) ImageSimpleHeader {
    int16_t width;
    int16_t height;
    int16_t ulx;
    int16_t uly;
    uint8_t transparent_color;
};

static_assert(sizeof(struct ImageSimpleHeader) == 9, "The structure needs to be packed.");

struct __attribute__((packed)) ImageBigHeader {
    int16_t ulx;
    int16_t uly;
    int16_t width;
    int16_t height;
    Color palette[3 * PALETTE_SIZE];
    uint8_t transparent_color;
};

static_assert(sizeof(struct ImageBigHeader) == 777, "The structure needs to be packed.");

struct ImageMultiFrameHeader {
    int16_t width;
    int16_t height;
    int16_t hotx;
    int16_t hoty;
    uint32_t* rows;
};

struct ImageMultiHeader {
    uint16_t image_count;
    struct ImageMultiFrameHeader* frames[];
};

extern std::filesystem::path ResourceManager_FilePathGameData;
extern std::filesystem::path ResourceManager_FilePathGameBase;
extern std::filesystem::path ResourceManager_FilePathGamePref;

extern bool ResourceManager_DisableEnhancedGraphics;

extern ColorIndex* ResourceManager_TeamRedColorIndexTable;
extern ColorIndex* ResourceManager_TeamGreenColorIndexTable;
extern ColorIndex* ResourceManager_TeamBlueColorIndexTable;
extern ColorIndex* ResourceManager_TeamGrayColorIndexTable;
extern ColorIndex* ResourceManager_TeamDerelictColorIndexTable;
extern ColorIndex* ResourceManager_MessageBoxWarningColorIndexTable;
extern ColorIndex* ResourceManager_MessageBoxNoticeColorIndexTable;
extern ColorIndex* ResourceManager_DarkeningColorIndexTable;
extern ColorIndex* ResourceManager_BrightnessColorIndexTable;

extern uint8_t* ResourceManager_Minimap;
extern uint8_t* ResourceManager_MinimapUnits;
extern uint8_t* ResourceManager_MinimapFov;
extern uint8_t* ResourceManager_MinimapBgImage;

extern uint16_t* ResourceManager_CargoMap;

extern Point ResourceManager_MapSize;
extern Point ResourceManager_MinimapWindowSize;
extern Point ResourceManager_MinimapWindowOffset;
extern double ResourceManager_MinimapWindowScale;
extern uint8_t* ResourceManager_MainmapBgImage;
extern int32_t ResourceManager_MainmapZoomLimit;

void ResourceManager_InitResources();
void ResourceManager_ExitGame(int32_t error_code);
void ResourceManager_Exit();
uint8_t* ResourceManager_ReadResource(ResourceID id);
[[nodiscard]] std::string ResourceManager_ReadEncodedResource(const ResourceID id);
uint8_t* ResourceManager_LoadResource(ResourceID id);
uint32_t ResourceManager_GetResourceSize(ResourceID id);
int32_t ResourceManager_ReadImageHeader(ResourceID id, struct ImageBigHeader* buffer);
int32_t ResourceManager_GetResourceFileID(ResourceID id);
const char* ResourceManager_GetResourceID(ResourceID id);
ResourceID ResourceManager_GetResourceID(std::string id);
void ResourceManager_Realloc(ResourceID id, uint8_t* buffer, int32_t data_size);
FILE* ResourceManager_GetFileHandle(ResourceID id);
FILE* ResourceManager_OpenFileResource(const std::string& string, const ResourceType type,
                                       const char* const mode = "rb", std::filesystem::path* path = nullptr);
FILE* ResourceManager_OpenFileResource(const ResourceID id, const ResourceType type, const char* const mode = "rb",
                                       std::filesystem::path* path = nullptr);
/* Loads the map and the screen of a game. A map that cannot be played is refused before anything changes.
 */
[[nodiscard]] bool ResourceManager_InitInGameAssets(int32_t world, const Point& needed_size = Point());
std::string ResourceManager_StringToUpperCase(const std::string& string);
std::string ResourceManager_StringToLowerCase(const std::string& string);
void ResourceManager_FreeResources();
void ResourceManager_InitClanUnitValues(uint16_t team);
void ResourceManager_InitHeatMaps(uint16_t team);
void ResourceManager_InitTeamInfo();
uint8_t* ResourceManager_GetBuffer(ResourceID id);
std::string ResourceManager_Sha256(const ResourceID world);
const std::string& ResourceManager_GetLanguageEntry(const uint32_t key);
Languages& ResourceManager_GetLanguages();
/* Shows the texts in a language, given by its tag. Any other value follows the system. The result is false if the
 * language could not be loaded.
 */
bool ResourceManager_SetLanguage(const std::string& language);
std::string ResourceManager_GetHelpEntry(const std::string& section, const int32_t position_x,
                                         const int32_t position_y);
[[nodiscard]] bool ResourceManager_GetUnitAttributes(const uint32_t index, UnitAttributes* const attributes);
std::shared_ptr<MissionManager> ResourceManager_GetMissionManager();
std::shared_ptr<Clans> ResourceManager_GetClans();
std::shared_ptr<Settings> ResourceManager_GetSettings();
SoundManager& ResourceManager_GetSoundManager();
PathsManager& ResourceManager_GetPathsManager();
Unit& ResourceManager_GetUnit(const ResourceID unit_type);
Units& ResourceManager_GetUnits();
TeamClanType ResourceManager_GetClanID(const std::string clan_id);
std::string ResourceManager_GetClanID(const TeamClanType clan_id);
[[nodiscard]] World* ResourceManager_GetActiveWorld();
/* The player's own folder of settings, logs and saves. The result is false if there is none.
 */
[[nodiscard]] bool ResourceManager_GetPrefPath(std::filesystem::path& path);
std::vector<std::filesystem::path> ResourceManager_GetFileList(const std::filesystem::path& folder,
                                                               const std::string& extension);

#define _(key) ResourceManager_GetLanguageEntry(0x##key).c_str()

#endif /* RESOURCE_MANAGER_HPP */
