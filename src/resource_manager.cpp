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

#include "resource_manager.hpp"

#include <SDL3/SDL.h>
#include <unicode/udata.h>

#include <algorithm>
#include <format>
#include <fstream>
#include <memory>
#include <mutex>
#include <sstream>
#include <string>
#include <thread>
#include <unordered_map>

#include "access.hpp"
#include "assertmenu.hpp"
#include "attributes.hpp"
#include "crash_context.hpp"
#include "crash_reporter.hpp"
#include "cursor.hpp"
#include "drawloadbar.hpp"
#include "enums.hpp"
#include "game_manager.hpp"
#include "gamesetup.hpp"
#include "gfx.hpp"
#include "hash.hpp"
#include "headless.hpp"
#include "help.hpp"
#include "language.hpp"
#include "menu.hpp"
#include "message_manager.hpp"
#include "missionmanager.hpp"
#include "order_log.hpp"
#include "paths_manager.hpp"
#include "randomizer.hpp"
#include "rpk/rpk_encoding.hpp"
#include "rpk/rpk_frame.hpp"
#include "screendump.h"
#include "settings.hpp"
#include "sha2.h"
#include "sound_manager.hpp"
#include "taskdebugger.hpp"
#include "units_manager.hpp"
#include "utf8.hpp"
#include "window_manager.hpp"
#include "world.hpp"

struct res_index {
    char tag[8];
    int32_t data_offset;
    int32_t data_size;
};

static_assert(sizeof(struct res_index) == 16, "The structure needs to be packed.");

struct res_header {
    char id[4];
    int32_t offset;
    int32_t size;
};

static_assert(sizeof(struct res_header) == 12, "The structure needs to be packed.");

struct GameResourceMeta {
    ResourceID res_file_item_index;
    uint8_t* resource_buffer;
    uint8_t res_file_id;
};

static constexpr int32_t ResourceManager_MinimumMemory = 6;
static constexpr int32_t ResourceManager_MinimumMemoryEnhancedGfx = 13;
static constexpr uintmax_t ResourceManager_MinimumDiskSpace = 1024 * 1024;

static const std::unordered_map<std::string, TeamClanType> ResourceManager_ClansLutStringKey = {
    {"Random", TEAM_CLAN_RANDOM},        {"Clan A", TEAM_CLAN_THE_CHOSEN}, {"Clan B", TEAM_CLAN_CRIMSON_PATH},
    {"Clan C", TEAM_CLAN_VON_GRIFFIN},   {"Clan D", TEAM_CLAN_AYERS_HAND}, {"Clan E", TEAM_CLAN_MUSASHI},
    {"Clan F", TEAM_CLAN_SACRED_EIGHTS}, {"Clan G", TEAM_CLAN_7_KNIGHTS},  {"Clan H", TEAM_CLAN_AXIS_INC}};

static const std::unordered_map<TeamClanType, std::string> ResourceManager_ClansLutEnumKey = {
    {TEAM_CLAN_RANDOM, "Random"},        {TEAM_CLAN_THE_CHOSEN, "Clan A"}, {TEAM_CLAN_CRIMSON_PATH, "Clan B"},
    {TEAM_CLAN_VON_GRIFFIN, "Clan C"},   {TEAM_CLAN_AYERS_HAND, "Clan D"}, {TEAM_CLAN_MUSASHI, "Clan E"},
    {TEAM_CLAN_SACRED_EIGHTS, "Clan F"}, {TEAM_CLAN_7_KNIGHTS, "Clan G"},  {TEAM_CLAN_AXIS_INC, "Clan H"}};

static std::unique_ptr<std::ofstream> ResourceManager_LogFile;
static std::mutex ResourceManager_LogMutex;
static std::thread::id ResourceManager_MainThreadID;
static std::shared_ptr<MissionManager> ResourceManager_MissionManager;
static std::shared_ptr<Attributes> ResourceManager_UnitAttributes;
static std::shared_ptr<Clans> ResourceManager_Clans;
static std::unique_ptr<Units> ResourceManager_Units;
static std::shared_ptr<Settings> ResourceManager_Settings;
static std::shared_ptr<Language> ResourceManager_LanguageManager;
static std::shared_ptr<Help> ResourceManager_HelpManager;
static std::unique_ptr<PathsManager> ResourceManager_PathsManager;
static std::unique_ptr<SoundManager> ResourceManager_SoundManager;
static std::unique_ptr<std::unordered_map<std::string, ResourceID>> ResourceManager_ResourceIDLUT;
static std::string ResourceManager_SystemLocale{"en-US"};

FILE* res_file_handle_array[2];
struct res_index* ResourceManager_ResItemTable;
struct GameResourceMeta* ResourceManager_ResMetaTable;
uint8_t ResourceManager_ResFileCount;
int32_t ResourceManager_ResItemCount;
int32_t resource_buffer_size;
ColorIndex* color_animation_buffer;

const uint8_t ResourceManager_TeamRedColorIndices[8] = {56, 57, 58, 59, 60, 61, 62, 63};
const uint8_t ResourceManager_TeamGreenColorIndices[8] = {32, 33, 34, 35, 36, 37, 38, 39};
const uint8_t ResourceManager_TeamBlueColorIndices[8] = {48, 49, 50, 51, 52, 53, 54, 55};
const uint8_t ResourceManager_TeamGrayColorIndices[8] = {255, 161, 172, 169, 216, 213, 212, 207};
const uint8_t ResourceManager_TeamDerelictColorIndices[8] = {216, 215, 214, 213, 212, 211, 210, 209};

ColorIndex* ResourceManager_TeamRedColorIndexTable;
ColorIndex* ResourceManager_TeamGreenColorIndexTable;
ColorIndex* ResourceManager_TeamBlueColorIndexTable;
ColorIndex* ResourceManager_TeamGrayColorIndexTable;
ColorIndex* ResourceManager_TeamDerelictColorIndexTable;
ColorIndex* ResourceManager_MessageBoxWarningColorIndexTable;
ColorIndex* ResourceManager_MessageBoxNoticeColorIndexTable;
ColorIndex* ResourceManager_DarkeningColorIndexTable;
ColorIndex* ResourceManager_BrightnessColorIndexTable;

uint8_t* ResourceManager_Minimap;
uint8_t* ResourceManager_MinimapUnits;
uint8_t* ResourceManager_MinimapFov;
uint8_t* ResourceManager_MinimapBgImage;

uint16_t* ResourceManager_CargoMap;

static std::unique_ptr<World> ResourceManager_ActiveWorld;

Point ResourceManager_MapSize;
Point ResourceManager_MinimapWindowSize;
Point ResourceManager_MinimapWindowOffset;
double ResourceManager_MinimapWindowScale;
uint8_t* ResourceManager_MainmapBgImage;
int32_t ResourceManager_MainmapZoomLimit;

std::filesystem::path ResourceManager_FilePathGameData;
std::filesystem::path ResourceManager_FilePathGameBase;
std::filesystem::path ResourceManager_FilePathGamePref;

bool ResourceManager_DisableEnhancedGraphics;

TeamUnits ResourceManager_TeamUnitsRed;
TeamUnits ResourceManager_TeamUnitsGreen;
TeamUnits ResourceManager_TeamUnitsBlue;
TeamUnits ResourceManager_TeamUnitsGray;
TeamUnits ResourceManager_TeamUnitsDerelict;

static void ResourceManager_InitSDL();
static void ResourceManager_TestMemory();
static void ResourceManager_TestDiskSpace();
static void ResourceManager_InitInternals();
static void ResourceManager_InitResourceHandler();
static void ResourceManager_PreloadPatches();
static void ResourceManager_InitIcu();
static void ResourceManager_LoadMaxResources();
static int32_t ResourceManager_InitResManager();
static void ResourceManager_TestMouse();
static bool ResourceManager_GetGameDataPath(std::filesystem::path& path);
static int32_t ResourceManager_BuildResourceTable(const std::filesystem::path filepath);
static int32_t ResourceManager_BuildColorTables();
static void ResourceManager_InitMinimapResources();
static void ResourceManager_InitMainmapResources();
static SDL_AssertState SDLCALL ResourceManager_AssertionHandler(const SDL_AssertData* data, void* userdata);
static void ResourceManager_LogOutputHandler(void* userdata, int category, SDL_LogPriority priority,
                                             const char* message);
static void ResourceManager_LogOutputFlush();
static void ResourceManager_InitLogFile();
static void ResourceManager_InitCrashReporter();
static void ResourceManager_InitAiLog();
static constexpr std::uintmax_t ResourceManager_LogFileSizeLimit = 1u * 1024u * 1024u;
static void Resourcemanager_InitLocale();
static void ResourceManager_InitLanguageManager();
static void ResourceManager_InitHelpManager();
static void ResourceManager_InitMissionManager();
static void ResourceManager_InitUnitAttributes();
static void ResourceManager_InitClans();
static void ResourceManager_InitSettings();
static void ResourceManager_InitUnits();
static void ResourceManager_InitPathsManager();
static void ResourceManager_InitSoundManager();
static void ResourceManager_DeinitSoundManager();
static void ResourceManager_ResetUnitsSprites();
static std::filesystem::path ResourceManager_GetFileResourcePath(const std::string& string,
                                                                 std::filesystem::path& path);
static std::filesystem::path ResourceManager_GetFileResourcePath(const std::string& string, const ResourceType type);
static bool ResourceManager_GetBasePath(std::filesystem::path& path);
static void ResourceManager_InitBasePath();
static void ResourceManager_InitPrefPath();
static void ResourceManager_InitGameDataPath();

/* Shows a message box of the system. A hidden game writes the text down instead.
 */
static void ResourceManager_ShowMessage(const SDL_MessageBoxFlags flags, const char* const title,
                                        const char* const message) {
    if (Headless_IsActive()) {
        Headless_ReportMessage(message);

    } else {
        SDL_ShowSimpleMessageBox(flags, title, message, nullptr);
    }
}

static inline std::filesystem::path ResourceManager_GetFileResourcePathPrefix(ResourceType type) {
    auto path{ResourceManager_FilePathGameData};

    switch (type) {
        case ResourceType_GameBase: {
            path = ResourceManager_FilePathGameBase;
        } break;

        case ResourceType_GamePref: {
            path = ResourceManager_FilePathGamePref;
        } break;

        case ResourceType_GameData: {
            path = ResourceManager_FilePathGameData;
        } break;
    }

    return path;
}

bool ResourceManager_GetBasePath(std::filesystem::path& path) {
    bool result;
    std::filesystem::path local_path;
    std::error_code ec;

    const auto platform = SDL_GetPlatform();

    if (!std::strcmp(platform, "Windows")) {
        const auto base_path = SDL_GetBasePath();

        // SDL_GetBasePath may fail if SDL is not initialized yet
        if (base_path) {
            local_path = std::filesystem::path(base_path).lexically_normal();
        }

        if (!std::filesystem::exists(local_path, ec) || ec) {
            local_path = std::filesystem::current_path(ec).lexically_normal();
        }

    } else if (!std::strcmp(platform, "Linux")) {
        const auto base_path = SDL_GetBasePath();

        /* self-contained packages such as the SteamOS one keep the game files next to the executable */
        if (base_path) {
            local_path = std::filesystem::path(base_path).lexically_normal();
        }

        if (!std::filesystem::exists(local_path / "PATCHES.RES", ec) || ec) {
            const auto xdg_data_dirs = SDL_getenv("XDG_DATA_DIRS");

            local_path.clear();

            if (xdg_data_dirs) {
                std::istringstream data(xdg_data_dirs);
                for (std::string xdg_data_dir; std::getline(data, xdg_data_dir, ':');) {
                    local_path = (std::filesystem::path(xdg_data_dir) / "max-port/").lexically_normal();

                    if (std::filesystem::exists(local_path, ec) && !ec) {
                        break;
                    }
                }
            }

            if (!std::filesystem::exists(local_path, ec) || ec) {
                local_path = std::filesystem::path("/usr/share/max-port/").lexically_normal();

                if (!std::filesystem::exists(local_path, ec) || ec) {
                    local_path = std::filesystem::path("/usr/local/share/max-port/").lexically_normal();

                    if (!std::filesystem::exists(local_path, ec) || ec) {
                        const auto xdg_data_home = SDL_getenv("XDG_DATA_HOME");

                        if (xdg_data_home) {
                            local_path = (std::filesystem::path(xdg_data_home) / "max-port/").lexically_normal();
                        }

#if SDL_VERSION_ATLEAST(2, 0, 1)
                        if (!std::filesystem::exists(local_path, ec) || ec) {
                            // SDL_GetPrefPath may fail if SDL is not initialized yet
                            auto pref_path = SDL_GetPrefPath("", "max-port");

                            if (pref_path) {
                                local_path = std::filesystem::path(pref_path).lexically_normal();
                                SDL_free(pref_path);
                            }
                        }
#endif /* SDL_VERSION_ATLEAST(2, 0, 1) */
                    }
                }
            }

            if (!std::filesystem::exists(local_path, ec) || ec) {
                local_path = std::filesystem::current_path(ec).lexically_normal();
            }
        }

    } else if (!std::strcmp(platform, "macOS")) {
        /* the Resources folder of the app bundle, or the folder of an executable outside of a bundle */
        const auto base_path = SDL_GetBasePath();

        if (base_path) {
            local_path = std::filesystem::path(base_path).lexically_normal();
        }
    }

    if (!std::filesystem::exists(local_path / "PATCHES.RES", ec) || ec) {
        result = false;

    } else {
        path = local_path;

        result = true;
    }

    return result;
}

bool ResourceManager_GetPrefPath(std::filesystem::path& path) {
    bool result;
    std::filesystem::path local_path;
    std::error_code ec;

    const auto platform = SDL_GetPlatform();

    if (!std::strcmp(platform, "Windows")) {
        std::filesystem::path base_path;

        if (ResourceManager_GetBasePath(base_path)) {
            if (std::filesystem::exists(base_path / ".portable", ec) && !ec) {
                local_path = base_path;
            }
        }

        if (!std::filesystem::exists(local_path, ec) || ec) {
#if SDL_VERSION_ATLEAST(2, 0, 1)
            // SDL_GetPrefPath may fail if SDL is not initialized yet
            auto pref_path = SDL_GetPrefPath("", "M.A.X. Port");

            if (pref_path) {
                local_path = std::filesystem::path(pref_path).lexically_normal();
                SDL_free(pref_path);
            } else
#endif /* SDL_VERSION_ATLEAST(2, 0, 1) */
            {
                const auto app_data = SDL_getenv("APPDATA");

                if (app_data) {
                    local_path = (std::filesystem::path(app_data) / "M.A.X. Port/").lexically_normal();
                }
            }
        }

    } else if (!std::strcmp(platform, "Linux")) {
        const auto xdg_data_home = SDL_getenv("XDG_DATA_HOME");

        if (xdg_data_home) {
            local_path = (std::filesystem::path(xdg_data_home) / "max-port/").lexically_normal();
        }

#if SDL_VERSION_ATLEAST(2, 0, 1)
        if (!std::filesystem::exists(local_path, ec) || ec) {
            // SDL_GetPrefPath may fail if SDL is not initialized yet
            auto pref_path = SDL_GetPrefPath("", "max-port");

            if (pref_path) {
                local_path = std::filesystem::path(pref_path).lexically_normal();
                SDL_free(pref_path);
            }
        }
#endif /* SDL_VERSION_ATLEAST(2, 0, 1) */

    } else if (!std::strcmp(platform, "macOS")) {
        /* ~/Library/Application Support/M.A.X. Port */
        auto pref_path = SDL_GetPrefPath("", "M.A.X. Port");

        if (pref_path) {
            local_path = std::filesystem::path(pref_path).lexically_normal();
            SDL_free(pref_path);
        }
    }

    if (std::filesystem::exists(local_path, ec) && !ec) {
        path = local_path;

        result = true;

    } else {
        result = false;
    }

    return result;
}

bool ResourceManager_GetGameDataPath(std::filesystem::path& path) {
    auto game_data_path = ResourceManager_GetSettings()->GetStringValue("game_data");
    auto local_path = std::filesystem::path(game_data_path).lexically_normal();
    std::error_code ec;
    bool result{false};

    if (std::filesystem::exists(local_path, ec) && !ec) {
        path = local_path;

        result = true;
    }

    return result;
}

void ResourceManager_InitBasePath() {
    if (!ResourceManager_GetBasePath(ResourceManager_FilePathGameBase)) {
        ResourceManager_ShowMessage(SDL_MESSAGEBOX_ERROR, _(cf05), _(2690));
        exit(EXIT_FAILURE);
    }
}

void ResourceManager_InitPrefPath() {
    if (!ResourceManager_GetPrefPath(ResourceManager_FilePathGamePref) && !Headless_IsActive()) {
        ResourceManager_ShowMessage(SDL_MESSAGEBOX_ERROR, _(cf05), _(416b));
        exit(EXIT_FAILURE);

    } else {
        Headless_PrepareFolder();
        ResourceManager_InitLogFile();

        SDL_SetLogOutputFunction(&ResourceManager_LogOutputHandler, nullptr);

        ResourceManager_InitCrashReporter();
    }
}

void ResourceManager_InitGameDataPath() {
    std::filesystem::path path;

    /* The configured folder must actually hold the game assets. The stored path may point to an
     * ejected CD-ROM or a moved installation, and a fresh install defaults to the working
     * directory, so a failed test is not an error, it starts the interactive first run setup.
     */
    if (!ResourceManager_GetGameDataPath(path) || !GameSetup_IsGameDataFolder(path)) {
        if (Headless_IsActive()) {
            Headless_ReportMessage(std::format("There is no MAX.RES in \"{}\", the folder of the setting game_data.",
                                               ResourceManager_GetSettings()->GetStringValue("game_data")));
            exit(EXIT_FAILURE);
        }

        if (!GameSetup_Run(path)) {
            exit(EXIT_SUCCESS);
        }
    }

    ResourceManager_FilePathGameData = path;
}

void ResourceManager_InitResources() {
    // nothing is available
    Resourcemanager_InitLocale();
    ResourceManager_InitResourceHandler();
    ResourceManager_PreloadPatches();
    // resources from patches are available
    ResourceManager_InitIcu();
    // ICU data is available
    ResourceManager_InitLanguageManager();
    // localized strings are available
    ResourceManager_InitBasePath();
    ResourceManager_InitPrefPath();
    // SDL file logging, resource file system base and pref paths are available
    ResourceManager_InitSettings();
    // game settings are available
    ResourceManager_InitSDL();
    // SDL video sub-system and logging are available, the first run setup can show native dialogs
    ResourceManager_InitGameDataPath();
    // resource file system game data path is available
    ResourceManager_TestMemory();
    ResourceManager_TestDiskSpace();
    // tested RAM and NVM space
    ResourceManager_LoadMaxResources();
    // MAX resources are available
    ResourceManager_InitUnitAttributes();
    // MAX unit attribute definitions are available
    ResourceManager_InitClans();
    // MAX clan definitions are available
    ResourceManager_InitUnits();
    // MAX unit definitions are available
    ResourceManager_InitPathsManager();
    // PathsManager is available
    Randomizer_Init();
    ResourceManager_InitInternals();
    ResourceManager_InitHelpManager();
    ResourceManager_InitMissionManager();
    ResourceManager_TestMouse();
}

void ResourceManager_InitSDL() {
    /* closing the window exits with the logos, so it must not also send SDL_EVENT_QUIT */
    SDL_SetHint(SDL_HINT_QUIT_ON_LAST_WINDOW_CLOSE, "0");

    if (!SDL_Init(SDL_INIT_VIDEO)) {
        ResourceManager_ShowMessage(SDL_MESSAGEBOX_ERROR, _(cf05), _(438a));
        SDL_Log("%s", _(438a));
        SDL_Log("%s.", SDL_GetError());

        SDL_Quit();
        exit(EXIT_FAILURE);
    }
}

void ResourceManager_TestMemory() {
    const int32_t memory = SDL_GetSystemRAM();

    if (memory < ResourceManager_MinimumMemory) {
        /// \todo Convert to std::vformat()
        SmartString message;

        message.Sprintf(200, _(d0a2), ResourceManager_MinimumMemory, memory);

        ResourceManager_ShowMessage(SDL_MESSAGEBOX_ERROR, _(cf05), message.GetCStr());
        SDL_Log("%s", message.GetCStr());

        SDL_Quit();
        exit(EXIT_FAILURE);
    }
}

void ResourceManager_TestDiskSpace() {
    std::error_code ec;
    const auto info = std::filesystem::space(ResourceManager_FilePathGamePref, ec);

    if (!ec && info.available < ResourceManager_MinimumDiskSpace) {
        /// \todo Convert to std::vformat()
        SmartString message;

        message.Sprintf(200, _(efb0), static_cast<float>(ResourceManager_MinimumDiskSpace) / (1024 * 1024));

        ResourceManager_ShowMessage(SDL_MESSAGEBOX_WARNING, _(b7f4), message.GetCStr());
        SDL_Log("%s", message.GetCStr());
    }
}

void ResourceManager_InitInternals() {
    auto language = ResourceManager_GetSettings()->GetStringValue("language");
    int32_t error_code;

    ResourceManager_SetSystemLocale(language);

    error_code = ResourceManager_InitResManager();

    if (error_code) {
        ResourceManager_ExitGame(error_code);
    }

    if (WindowManager_Init()) {
        ResourceManager_ExitGame(EXIT_CODE_SCREEN_INIT_FAILED);
    }

    mouse_set_wheel_sensitivity(ResourceManager_GetSettings()->GetNumericValue("mouse_wheel_sensitivity"));

    if (!Headless_IsActive()) {
        SDL_SetAssertionHandler(&ResourceManager_AssertionHandler, nullptr);
    }

    ResourceManager_InitAiLog();

    if (SDL_GetSystemRAM() < ResourceManager_MinimumMemoryEnhancedGfx) {
        ResourceManager_GetSettings()->SetNumericValue("enhanced_graphics", false);
    }

    ResourceManager_DisableEnhancedGraphics = !ResourceManager_GetSettings()->GetNumericValue("enhanced_graphics");

    ResourceManager_InitSoundManager();
    register_pause(-1, nullptr);
    screendump_register(GNW_KB_KEY_LALT_C, screendump_save);
}

void ResourceManager_TestMouse() {
    if (!mouse_query_exist()) {
        ResourceManager_ExitGame(EXIT_CODE_NO_MOUSE);
    }
}

void ResourceManager_ExitGame(int32_t error_code) {
    const char* const ResourceManager_ErrorCodes[] = {"",      _(1347), _(c164), _(c116), _(9edb), _(6bc6),
                                                      _(5ced), _(3b69), _(c499), _(4afd), _(bc1c), _(908e),
                                                      _(b2b3), _(00a7), _(eb11), _(3004), _(07f8)};

    if (((error_code == EXIT_CODE_NO_ERROR) || (error_code == EXIT_CODE_THANKS)) && !Headless_IsActive()) {
        menu_draw_exit_logos();
    }

    std::string_view exit_message{ResourceManager_ErrorCodes[error_code]};
    const auto first = exit_message.find_first_not_of(" \r\n");

    if (first != std::string_view::npos) {
        exit_message = exit_message.substr(first, exit_message.find_last_not_of(" \r\n") - first + 1);

        SDL_Log("%.*s", static_cast<int>(exit_message.size()), exit_message.data());
        Headless_ReportMessage(exit_message);
    }

    ResourceManager_Exit();
}

void ResourceManager_Exit() {
    ORDER_LOG_SHUTDOWN();

    ResourceManager_DeinitSoundManager();
    win_exit();
    ResourceManager_PathsManager.reset();
    SDL_Quit();

    exit(Headless_GetExitCode());
}

void ResourceManager_InitResourceHandler() {
    ResourceManager_ResMetaTable = new (std::nothrow) GameResourceMeta[RESOURCE_E];
    ResourceManager_ResFileCount = 0;
    ResourceManager_ResItemCount = 0;

    if (ResourceManager_ResMetaTable) {
        for (int32_t i = 0; i < RESOURCE_E; ++i) {
            ResourceManager_ResMetaTable[i].resource_buffer = nullptr;
            ResourceManager_ResMetaTable[i].res_file_item_index = INVALID_ID;
            ResourceManager_ResMetaTable[i].res_file_id = 0;
        }

    } else {
        ResourceManager_ShowMessage(SDL_MESSAGEBOX_ERROR, "M.A.X. Error", "Insufficient memory for resource tables.");
        exit(EXIT_FAILURE);
    }
}

void ResourceManager_PreloadPatches() {
    std::filesystem::path path{"./"};

    if (!ResourceManager_GetBasePath(path)) {
        ResourceManager_ShowMessage(SDL_MESSAGEBOX_ERROR, "M.A.X. Error",
                                    "Failed to obtain application base directory.");
        exit(EXIT_FAILURE);
    }

    if (ResourceManager_BuildResourceTable(
            (ResourceManager_GetFileResourcePath("PATCHES.RES", path)).lexically_normal()) != EXIT_CODE_NO_ERROR) {
        ResourceManager_ShowMessage(SDL_MESSAGEBOX_ERROR, "M.A.X. Error", "Failed to load PATCHES.RES.");
        exit(EXIT_FAILURE);
    }
}

/* ICU reads its data from the buffer until the process ends. */
void ResourceManager_InitIcu() {
    size_t size{0};
    uint8_t* const data = ResourceManager_ReadPackedResource(ICU_DATA, &size);
    UErrorCode status = data ? U_ZERO_ERROR : U_MISSING_RESOURCE_ERROR;

    udata_setCommonData(data, &status);

    if (U_FAILURE(status)) {
        SDL_aligned_free(data);
        ResourceManager_ShowMessage(SDL_MESSAGEBOX_ERROR, "M.A.X. Error",
                                    "Failed to load the ICU data from PATCHES.RES.");
        exit(EXIT_FAILURE);
    }
}

void ResourceManager_LoadMaxResources() {
    if (ResourceManager_BuildResourceTable(
            (ResourceManager_GetFileResourcePath("MAX.RES", ResourceManager_FilePathGameData)).lexically_normal()) !=
        EXIT_CODE_NO_ERROR) {
        /// \todo Convert to translated string
        ResourceManager_ShowMessage(SDL_MESSAGEBOX_ERROR, "M.A.X. Error", "Failed to load MAX.RES.");
        SDL_Log("%s", "Failed to load MAX.RES.");

        SDL_Quit();
        exit(EXIT_FAILURE);
    }
}

int32_t ResourceManager_InitResManager() {
    int32_t result;

    if (ResourceManager_BuildColorTables()) {
        Cursor_Init();

        result = EXIT_CODE_NO_ERROR;

    } else {
        result = EXIT_CODE_INSUFFICIENT_MEMORY;
    }

    return result;
}

uint8_t* ResourceManager_ReadResource(ResourceID id) {
    uint8_t* resource_buffer;

    if (id < MEM_END || id >= RESOURCE_E) {
        resource_buffer = nullptr;

    } else {
        if (ResourceManager_ResMetaTable == nullptr ||
            ResourceManager_ResMetaTable[id].res_file_item_index == INVALID_ID) {
            resource_buffer = nullptr;

        } else {
            FILE* fp = res_file_handle_array[ResourceManager_ResMetaTable[id].res_file_id];
            int32_t data_size =
                ResourceManager_ResItemTable[ResourceManager_ResMetaTable[id].res_file_item_index].data_size;
            int32_t data_offset =
                ResourceManager_ResItemTable[ResourceManager_ResMetaTable[id].res_file_item_index].data_offset;

            fseek(fp, data_offset, SEEK_SET);

            uint8_t* buffer = new (std::nothrow) uint8_t[data_size + sizeof('\0')];
            if (!buffer) {
                ResourceManager_ExitGame(EXIT_CODE_INSUFFICIENT_MEMORY);
            }

            if (!fread(buffer, data_size, 1, fp)) {
                ResourceManager_ExitGame(EXIT_CODE_CANNOT_READ_RES_FILE);
            }

            buffer[data_size] = '\0';
            resource_buffer = buffer;
        }
    }

    return resource_buffer;
}

std::string ResourceManager_ReadEncodedResource(const ResourceID id) {
    const uint32_t size = ResourceManager_GetResourceSize(id);
    uint8_t* const data = ResourceManager_ReadResource(id);
    std::string text;

    if (data) {
        Rpk::Decode(data, size);
        text.assign(reinterpret_cast<const char*>(data), size);

        delete[] data;
    }

    return text;
}

/* Decodes and unpacks a packed resource into a 16-byte aligned buffer that the caller releases with
 * SDL_aligned_free. Returns nullptr if the resource is missing or damaged.
 */
uint8_t* ResourceManager_ReadPackedResource(const ResourceID id, size_t* const size) {
    const uint32_t frame_size = ResourceManager_GetResourceSize(id);
    uint8_t* const frame = ResourceManager_ReadResource(id);
    uint8_t* content = nullptr;

    *size = 0;

    if (frame) {
        Rpk::Decode(frame, frame_size);

        const size_t content_size = Rpk::GetFrameContentSize(frame, frame_size);

        if (content_size > 0) {
            content = static_cast<uint8_t*>(SDL_aligned_alloc(16, content_size));
        }

        if (content && Rpk::UnpackFrame(frame, frame_size, content, content_size)) {
            *size = content_size;

        } else {
            SDL_aligned_free(content);
            content = nullptr;
        }

        delete[] frame;
    }

    return content;
}

uint8_t* ResourceManager_LoadResource(ResourceID id) {
    uint8_t* resource_buffer;

    if (id == INVALID_ID) {
        resource_buffer = nullptr;
    } else {
        SDL_assert(id < MEM_END);

        if (ResourceManager_ResMetaTable[id].res_file_item_index == INVALID_ID) {
            resource_buffer = nullptr;
        } else {
            if ((resource_buffer = ResourceManager_ResMetaTable[id].resource_buffer) == nullptr) {
                FILE* fp = res_file_handle_array[ResourceManager_ResMetaTable[id].res_file_id];
                int32_t data_size =
                    ResourceManager_ResItemTable[ResourceManager_ResMetaTable[id].res_file_item_index].data_size;
                int32_t data_offset =
                    ResourceManager_ResItemTable[ResourceManager_ResMetaTable[id].res_file_item_index].data_offset;

                fseek(fp, data_offset, SEEK_SET);

                resource_buffer = new (std::nothrow) uint8_t[data_size];
                if (!resource_buffer) {
                    ResourceManager_ExitGame(EXIT_CODE_INSUFFICIENT_MEMORY);
                }

                if (!fread(resource_buffer, data_size, 1, fp)) {
                    ResourceManager_ExitGame(EXIT_CODE_CANNOT_READ_RES_FILE);
                }

                ResourceManager_ResMetaTable[id].resource_buffer = resource_buffer;
                resource_buffer_size += data_size;
            }
        }
    }

    return resource_buffer;
}

uint32_t ResourceManager_GetResourceSize(ResourceID id) {
    uint32_t data_size;

    if (id == INVALID_ID || ResourceManager_ResMetaTable == nullptr ||
        ResourceManager_ResMetaTable[id].res_file_item_index == INVALID_ID) {
        data_size = 0;
    } else {
        data_size = ResourceManager_ResItemTable[ResourceManager_ResMetaTable[id].res_file_item_index].data_size;
    }

    return data_size;
}

int32_t ResourceManager_ReadImageHeader(ResourceID id, struct ImageBigHeader* buffer) {
    int32_t result;

    SDL_assert(ResourceManager_ResMetaTable);

    if (id == INVALID_ID || ResourceManager_ResMetaTable[id].res_file_item_index == INVALID_ID) {
        result = false;
    } else {
        FILE* fp = res_file_handle_array[ResourceManager_ResMetaTable[id].res_file_id];
        int32_t data_offset =
            ResourceManager_ResItemTable[ResourceManager_ResMetaTable[id].res_file_item_index].data_offset;

        fseek(fp, data_offset, SEEK_SET);

        if (!fread(buffer, sizeof(struct ImageBigHeader), 1, fp)) {
            ResourceManager_ExitGame(EXIT_CODE_CANNOT_READ_RES_FILE);
        }

        result = true;
    }

    return result;
}

int32_t ResourceManager_GetResourceFileID(ResourceID id) {
    return ResourceManager_ResMetaTable[id].res_file_item_index;
}

const char* ResourceManager_GetResourceID(ResourceID id) { return ResourceManager_ResourceIdList[id]; }

ResourceID ResourceManager_GetResourceID(std::string id) {
    if (!ResourceManager_ResourceIDLUT) {
        ResourceManager_ResourceIDLUT = std::make_unique<std::unordered_map<std::string, ResourceID>>();

        for (size_t i = 0; i < RESOURCE_E; ++i) {
            /* Numbers of dropped resources have no name. */
            if (ResourceManager_ResourceIdList[i]) {
                (*ResourceManager_ResourceIDLUT)[ResourceManager_ResourceIdList[i]] = static_cast<ResourceID>(i);
            }
        }
    }

    auto it = ResourceManager_ResourceIDLUT->find(id);

    return (it != ResourceManager_ResourceIDLUT->end()) ? it->second : INVALID_ID;
}

FILE* ResourceManager_GetFileHandle(ResourceID id) {
    FILE* fp;

    if (id == INVALID_ID || ResourceManager_ResMetaTable[id].res_file_item_index == INVALID_ID) {
        fp = nullptr;
    } else {
        fp = res_file_handle_array[ResourceManager_ResMetaTable[id].res_file_id];
        int32_t data_offset =
            ResourceManager_ResItemTable[ResourceManager_ResMetaTable[id].res_file_item_index].data_offset;

        fseek(fp, data_offset, SEEK_SET);
    }

    return fp;
}

std::filesystem::path ResourceManager_GetFileResourcePath(const std::string& string, std::filesystem::path& path) {
    auto filename = ResourceManager_StringToLowerCase(string);
    auto filepath = (path / filename).lexically_normal();
    std::error_code ec;

    if (!std::filesystem::exists(filepath, ec) || ec) {
        filename = ResourceManager_StringToUpperCase(string);
        filepath = (path / filename).lexically_normal();

        if (!std::filesystem::exists(filepath, ec) || ec) {
            filepath = string;
        }
    }

    return filepath;
}

std::filesystem::path ResourceManager_GetFileResourcePath(const std::string& string, const ResourceType type) {
    auto filename = ResourceManager_StringToLowerCase(string);
    auto pathprefix = ResourceManager_GetFileResourcePathPrefix(type);
    auto filepath = (pathprefix / filename).lexically_normal();
    std::error_code ec;

    if (!std::filesystem::exists(filepath, ec) || ec) {
        filename = ResourceManager_StringToUpperCase(string);
        filepath = (pathprefix / filename).lexically_normal();

        if (!std::filesystem::exists(filepath, ec) || ec) {
            filepath = string;
        }
    }

    return filepath;
}

FILE* ResourceManager_OpenFileResource(const std::string& string, const ResourceType type, const char* const mode,
                                       std::filesystem::path* path) {
    FILE* handle{nullptr};
    auto filepath = ResourceManager_GetFileResourcePath(string, type);

    handle = fopen(filepath.string().c_str(), mode);

    if (handle && path) {
        *path = filepath;
    }

    return handle;
}

FILE* ResourceManager_OpenFileResource(const ResourceID id, const ResourceType type, const char* const mode,
                                       std::filesystem::path* path) {
    char* resource{reinterpret_cast<char*>(ResourceManager_ReadResource(id))};
    FILE* handle{nullptr};

    if (resource) {
        handle = ResourceManager_OpenFileResource(resource, type, mode, path);

        delete[] resource;
    }

    return handle;
}

ResourceID ResourceManager_GetResourceID(int32_t index) {
    const char* const tag = ResourceManager_ResItemTable[index].tag;

    return ResourceManager_GetResourceID(std::string(tag, std::find(tag, tag + sizeof(res_index::tag), '\0')));
}

void ResourceManager_Realloc(ResourceID id, uint8_t* buffer, int32_t data_size) {
    if (ResourceManager_ResMetaTable[id].resource_buffer) {
        delete[] ResourceManager_ResMetaTable[id].resource_buffer;
        resource_buffer_size -=
            ResourceManager_ResItemTable[ResourceManager_ResMetaTable[id].res_file_item_index].data_size;
    }

    ResourceManager_ResMetaTable[id].resource_buffer = buffer;
    resource_buffer_size += data_size;
}

int32_t ResourceManager_GetFileOffset(ResourceID id) {
    int32_t data_offset;

    if (id == INVALID_ID || ResourceManager_ResMetaTable[id].res_file_item_index == INVALID_ID) {
        data_offset = 0;
    } else {
        data_offset = ResourceManager_ResItemTable[ResourceManager_ResMetaTable[id].res_file_item_index].data_offset;
    }

    return data_offset;
}

void ResourceManager_FreeResources() {
    Cursor_Hide();

    for (int16_t i = 0; i < MEM_END; ++i) {
        if (ResourceManager_ResMetaTable[i].resource_buffer) {
            delete[] ResourceManager_ResMetaTable[i].resource_buffer;
            ResourceManager_ResMetaTable[i].resource_buffer = nullptr;
        }
    }

    ResourceManager_ResetUnitsSprites();

    resource_buffer_size = 0;

    Cursor_Init();
    Cursor_SetCursor(CURSOR_HAND);
    Cursor_Show();
}

int32_t ResourceManager_BuildColorTables() {
    int32_t result;
    ColorIndex* aligned_buffer;

    color_animation_buffer = new (std::nothrow) ColorIndex[16 * PALETTE_SIZE + PALETTE_SIZE];
    aligned_buffer =
        reinterpret_cast<ColorIndex*>(((reinterpret_cast<intptr_t>(color_animation_buffer) + PALETTE_SIZE) >> 8) << 8);

    if (color_animation_buffer) {
        ResourceManager_TeamRedColorIndexTable = &aligned_buffer[0 * PALETTE_SIZE];
        ResourceManager_TeamGreenColorIndexTable = &aligned_buffer[1 * PALETTE_SIZE];
        ResourceManager_TeamBlueColorIndexTable = &aligned_buffer[2 * PALETTE_SIZE];
        ResourceManager_TeamGrayColorIndexTable = &aligned_buffer[3 * PALETTE_SIZE];
        ResourceManager_TeamDerelictColorIndexTable = &aligned_buffer[4 * PALETTE_SIZE];
        ResourceManager_MessageBoxWarningColorIndexTable = &aligned_buffer[5 * PALETTE_SIZE];
        ResourceManager_MessageBoxNoticeColorIndexTable = &aligned_buffer[6 * PALETTE_SIZE];
        ResourceManager_DarkeningColorIndexTable = &aligned_buffer[7 * PALETTE_SIZE];
        ResourceManager_BrightnessColorIndexTable = &aligned_buffer[8 * PALETTE_SIZE];

        {
            ColorIndex* buffer = &aligned_buffer[15 * PALETTE_SIZE];

            for (int32_t i = 0; i < PALETTE_SIZE; ++i) {
                ResourceManager_TeamDerelictColorIndexTable[i] = i;
                ResourceManager_TeamGrayColorIndexTable[i] = i;
                ResourceManager_TeamBlueColorIndexTable[i] = i;
                ResourceManager_TeamGreenColorIndexTable[i] = i;
                ResourceManager_TeamRedColorIndexTable[i] = i;
                buffer[i] = i;
            }
        }

        {
            int32_t j = 0;
            int32_t k = 32;

            while (j < 24) {
                if (j == 8) {
                    k += 8;
                }
                ResourceManager_TeamRedColorIndexTable[k] = ResourceManager_TeamRedColorIndices[j & 7];
                ResourceManager_TeamGreenColorIndexTable[k] = ResourceManager_TeamGreenColorIndices[j & 7];
                ResourceManager_TeamBlueColorIndexTable[k] = ResourceManager_TeamBlueColorIndices[j & 7];
                ResourceManager_TeamGrayColorIndexTable[k] = ResourceManager_TeamGrayColorIndices[j & 7];
                ResourceManager_TeamDerelictColorIndexTable[k] = ResourceManager_TeamDerelictColorIndices[j & 7];
                k++;
                j++;
            }
        }

        ResourceManager_TeamUnitsRed.hash_team_id = HASH_TEAM_RED;
        ResourceManager_TeamUnitsRed.color_index_table = ResourceManager_TeamRedColorIndexTable;

        ResourceManager_TeamUnitsGreen.hash_team_id = HASH_TEAM_GREEN;
        ResourceManager_TeamUnitsGreen.color_index_table = ResourceManager_TeamGreenColorIndexTable;

        ResourceManager_TeamUnitsBlue.hash_team_id = HASH_TEAM_BLUE;
        ResourceManager_TeamUnitsBlue.color_index_table = ResourceManager_TeamBlueColorIndexTable;

        ResourceManager_TeamUnitsGray.hash_team_id = HASH_TEAM_GRAY;
        ResourceManager_TeamUnitsGray.color_index_table = ResourceManager_TeamGrayColorIndexTable;

        ResourceManager_TeamUnitsDerelict.hash_team_id = HASH_TEAM_DERELICT;
        ResourceManager_TeamUnitsDerelict.color_index_table = ResourceManager_TeamDerelictColorIndexTable;

        result = 1;
    } else {
        result = 0;
    }

    return result;
}

int32_t ResourceManager_BuildResourceTable(const std::filesystem::path filepath) {
    int32_t result;
    FILE* fp;
    struct res_header header;

    fp = fopen(filepath.string().c_str(), "rb");

    res_file_handle_array[ResourceManager_ResFileCount] = fp;

    if (fp) {
        if (fread(&header, sizeof(header), 1, fp)) {
            if (!strncmp("RES0", header.id, sizeof(res_header::id))) {
                if (ResourceManager_ResItemTable) {
                    ResourceManager_ResItemTable = static_cast<struct res_index*>(
                        SDL_realloc(static_cast<void*>(ResourceManager_ResItemTable),
                                    header.size + ResourceManager_ResItemCount * sizeof(struct res_index)));
                } else {
                    ResourceManager_ResItemTable = static_cast<struct res_index*>(SDL_malloc(header.size));
                }

                if (ResourceManager_ResItemTable) {
                    fseek(fp, header.offset, SEEK_SET);
                    if (fread(&ResourceManager_ResItemTable[ResourceManager_ResItemCount], header.size, 1, fp)) {
                        int16_t new_item_count = ResourceManager_ResItemCount + header.size / sizeof(struct res_index);

                        for (int32_t i = ResourceManager_ResItemCount; i < new_item_count; ++i) {
                            ResourceID id = ResourceManager_GetResourceID(i);
                            if (id != INVALID_ID &&
                                ResourceManager_ResMetaTable[id].res_file_item_index == INVALID_ID) {
                                ResourceManager_ResMetaTable[id].res_file_item_index = static_cast<ResourceID>(i);
                                ResourceManager_ResMetaTable[id].res_file_id = ResourceManager_ResFileCount;
                            }
                        }

                        ResourceManager_ResItemCount = new_item_count;
                        ++ResourceManager_ResFileCount;
                        result = EXIT_CODE_NO_ERROR;
                    } else {
                        result = EXIT_CODE_CANNOT_READ_RES_FILE;
                    }
                } else {
                    result = EXIT_CODE_INSUFFICIENT_MEMORY;
                }
            } else {
                result = EXIT_CODE_RES_FILE_INVALID_ID;
            }
        } else {
            result = EXIT_CODE_CANNOT_READ_RES_FILE;
        }
    } else {
        result = EXIT_CODE_RES_FILE_NOT_FOUND;
    }

    return result;
}

std::string ResourceManager_StringToUpperCase(const std::string& string) { return utf8_toupper_str(string); }

std::string ResourceManager_StringToLowerCase(const std::string& string) { return utf8_tolower_str(string); }

void ResourceManager_InitMinimapResources() {
    const WindowInfo* mmw = WindowManager_GetWindow(WINDOW_MINIMAP);
    const int32_t mmw_width{mmw->window.lrx - mmw->window.ulx + 1};
    const int32_t mmw_height{mmw->window.lry - mmw->window.uly + 1};

    delete[] ResourceManager_MinimapFov;
    ResourceManager_MinimapFov = nullptr;

    delete[] ResourceManager_Minimap;
    ResourceManager_Minimap = nullptr;

    delete[] ResourceManager_MinimapUnits;
    ResourceManager_MinimapUnits = nullptr;

    ResourceManager_MinimapFov = new (std::nothrow) uint8_t[ResourceManager_MapSize.x * ResourceManager_MapSize.y];
    ResourceManager_Minimap = new (std::nothrow) uint8_t[ResourceManager_MapSize.x * ResourceManager_MapSize.y];
    ResourceManager_MinimapUnits = new (std::nothrow) uint8_t[ResourceManager_MapSize.x * ResourceManager_MapSize.y];

    if (ResourceManager_MinimapFov == nullptr || ResourceManager_Minimap == nullptr ||
        ResourceManager_MinimapUnits == nullptr) {
        ResourceManager_ExitGame(EXIT_CODE_INSUFFICIENT_MEMORY);
    }

    SDL_assert(mmw_width == mmw_height);

    Point offset;
    Point map_size{ResourceManager_MapSize};
    double scale{1.0};

    if (ResourceManager_MapSize.x != mmw_width || ResourceManager_MapSize.y != mmw_height) {
        if (ResourceManager_MapSize.x > ResourceManager_MapSize.y) {
            if (ResourceManager_MapSize.x == mmw_width) {
                map_size.x = mmw_width;
                map_size.y = ResourceManager_MapSize.y;
                offset.y = (mmw_height - map_size.y) / 2;

            } else {
                scale = static_cast<double>(mmw_width) / ResourceManager_MapSize.x;

                map_size.x = mmw_width;
                map_size.y = ResourceManager_MapSize.y * scale;
                offset.y = (mmw_height - map_size.y) / 2;
            }

        } else if (ResourceManager_MapSize.x == ResourceManager_MapSize.y) {
            map_size.x = mmw_width;
            map_size.y = mmw_height;
            scale = static_cast<double>(mmw_width) / ResourceManager_MapSize.x;

        } else {
            if (ResourceManager_MapSize.y == mmw_height) {
                map_size.x = ResourceManager_MapSize.x;
                map_size.y = mmw_height;
                offset.x = (mmw_width - map_size.x) / 2;

            } else {
                scale = static_cast<double>(mmw_height) / ResourceManager_MapSize.y;

                map_size.x = ResourceManager_MapSize.x * scale;
                map_size.y = mmw_height;
                offset.x = (mmw_width - map_size.x) / 2;
            }
        }
    }

    ResourceManager_MinimapWindowSize = map_size;
    ResourceManager_MinimapWindowOffset = offset;
    ResourceManager_MinimapWindowScale = scale;
}

void ResourceManager_InitMainmapResources() {
    const WindowInfo* mmw = WindowManager_GetWindow(WINDOW_MAIN_MAP);
    const int32_t mmw_width{mmw->window.lrx - mmw->window.ulx + 1};
    const int32_t mmw_height{mmw->window.lry - mmw->window.uly + 1};

    delete[] ResourceManager_MainmapBgImage;
    ResourceManager_MainmapBgImage = new (std::nothrow) uint8_t[mmw_width * mmw_height];

    buf_to_buf(mmw->buffer, mmw_width, mmw_height, mmw->width, ResourceManager_MainmapBgImage, mmw_width);

    ResourceManager_MainmapZoomLimit = std::max(std::min(WindowManager_MapWidth / ResourceManager_MapSize.x,
                                                         WindowManager_MapHeight / ResourceManager_MapSize.y),
                                                4);
}

void ResourceManager_InitInGameAssets(int32_t world) {
    WindowInfo* window = WindowManager_GetWindow(WINDOW_MAIN_WINDOW);
    int32_t progress_bar_value;
    uint16_t map_layer_count = 0;
    Point map_layer_dimensions[12];
    int32_t map_minimap_count;
    int32_t file_position;
    int32_t file_offset;
    uint16_t map_tile_count = 0;

    ResourceManager_GetSettings()->SetNumericValue("world", world);

    UnitsManager_GroundCoverUnits.Clear();
    UnitsManager_MobileLandSeaUnits.Clear();
    UnitsManager_ParticleUnits.Clear();
    UnitsManager_StationaryUnits.Clear();
    UnitsManager_MobileAirUnits.Clear();

    Hash_UnitHash.Clear();
    Hash_MapHash.Clear();

    GameManager_SelectedUnit = nullptr;

    ResourceManager_CargoMap = nullptr;

    ResourceManager_ActiveWorld.reset();

    delete[] ResourceManager_MinimapBgImage;
    ResourceManager_MinimapBgImage = nullptr;

    ResourceManager_GetSoundManager().FreeMusic();

    WindowManager_LoadBigImage(FRAMEPIC, window, window->width, true, false, -1, -1, false, true);

    const WindowInfo* mmw = WindowManager_GetWindow(WINDOW_MINIMAP);
    const int32_t mmw_width{mmw->window.lrx - mmw->window.ulx + 1};
    const int32_t mmw_height{mmw->window.lry - mmw->window.uly + 1};

    ResourceManager_MinimapBgImage = new (std::nothrow) uint8_t[mmw_width * mmw_height];

    buf_to_buf(mmw->buffer, mmw_width, mmw_height, mmw->width, ResourceManager_MinimapBgImage, mmw_width);

    GameManager_InitLandingSequenceMenu(GameManager_GameState == GAME_STATE_7_SITE_SELECT);

    win_draw(window->id);

    const ResourceID world_resource_id = static_cast<ResourceID>(SNOW_1 + world);

    ResourceManager_ActiveWorld = std::make_unique<World>(world_resource_id);

    ResourceManager_MapSize = ResourceManager_ActiveWorld->GetMapSize();

    Hash_MapHash.SetMapSize(ResourceManager_MapSize);

    ResourceManager_InitMainmapResources();
    ResourceManager_InitMinimapResources();

    const uint32_t map_cell_count = static_cast<uint32_t>(ResourceManager_MapSize.x * ResourceManager_MapSize.y);

    memcpy(ResourceManager_MinimapFov, ResourceManager_ActiveWorld->GetMinimapFov(), map_cell_count);
    memcpy(ResourceManager_Minimap, ResourceManager_MinimapFov, map_cell_count);

    DrawLoadBar load_bar(_(df4f));

    if (!ResourceManager_ActiveWorld->LoadFullMap(&load_bar)) {
        SDL_Log("ResourceManager: Failed to load full World data.");
        ResourceManager_ExitGame(EXIT_CODE_CANNOT_READ_RES_FILE);
    }

    MessageManager_BuildMessageBoxColorTables(ResourceManager_ActiveWorld.get());

    ResourceManager_CargoMap = ResourceManager_ActiveWorld->GetCargoMap();
    ResourceManager_MinimapWindowSize = ResourceManager_ActiveWorld->GetMinimapWindowSize();
    ResourceManager_MinimapWindowOffset = ResourceManager_ActiveWorld->GetMinimapWindowOffset();
    ResourceManager_MinimapWindowScale = ResourceManager_ActiveWorld->GetMinimapWindowScale();
}

void ResourceManager_SetClanUpgradesFromClans(const std::string& clan_id, ResourceID unit_type,
                                              UnitValues* unit_values) {
    auto clans = ResourceManager_GetClans();
    if (clans) {
        const Clans::AttributeID attrib_map[] = {
            Clans::ATTRIB_ATTACK_RATING,     // ATTRIB_ATTACK
            Clans::ATTRIB_SHOTS_PER_TURN,    // ATTRIB_ROUNDS
            Clans::ATTRIB_ATTACK_RANGE,      // ATTRIB_RANGE
            Clans::ATTRIB_ARMOR_RATING,      // ATTRIB_ARMOR
            Clans::ATTRIB_HIT_POINTS,        // ATTRIB_HITS
            Clans::ATTRIB_MOVEMENT_POINTS,   // ATTRIB_SPEED
            Clans::ATTRIB_SCAN_RANGE,        // ATTRIB_SCAN
            Clans::ATTRIB_TURNS_TO_BUILD,    // ATTRIB_TURNS
            Clans::ATTRIB_AMMUNITION,        // ATTRIB_AMMO
            Clans::ATTRIB_MOVE_AND_FIRE,     // ATTRIB_MOVE_AND_FIRE
            Clans::ATTRIB_MOVEMENT_POINTS,   // ATTRIB_FUEL (cannot happen, must be skipped)
            Clans::ATTRIB_STORAGE_CAPACITY,  // ATTRIB_STORAGE
            Clans::ATTRIB_BLAST_RADIUS,      // ATTRIB_ATTACK_RADIUS
            Clans::ATTRIB_EXPERIENCE,        // ATTRIB_AGENT_ADJUST
        };

        for (int32_t i = ATTRIB_ATTACK; i < ATTRIB_COUNT; ++i) {
            if (i == ATTRIB_FUEL) {
                continue;
            }

            int32_t value = clans->GetUnitTradeoff(clan_id, unit_type, attrib_map[i]);

            if (value != 0) {
                unit_values->AddAttribute(i, value);
            }
        }
    }
}

void ResourceManager_InitClanUnitValues(uint16_t team) {
    SmartPointer<UnitValues> unit_values;
    TeamUnits* team_units{nullptr};
    int32_t team_clan{TEAM_CLAN_RANDOM};

    switch (team) {
        case PLAYER_TEAM_RED: {
            team_units = &ResourceManager_TeamUnitsRed;
            team_clan = ResourceManager_GetSettings()->GetNumericValue("red_team_clan");
        } break;

        case PLAYER_TEAM_GREEN: {
            team_units = &ResourceManager_TeamUnitsGreen;
            team_clan = ResourceManager_GetSettings()->GetNumericValue("green_team_clan");
        } break;

        case PLAYER_TEAM_BLUE: {
            team_units = &ResourceManager_TeamUnitsBlue;
            team_clan = ResourceManager_GetSettings()->GetNumericValue("blue_team_clan");
        } break;

        case PLAYER_TEAM_GRAY: {
            team_units = &ResourceManager_TeamUnitsGray;
            team_clan = ResourceManager_GetSettings()->GetNumericValue("gray_team_clan");
        } break;

        case PLAYER_TEAM_ALIEN: {
            team_units = &ResourceManager_TeamUnitsDerelict;
            team_clan = TEAM_CLAN_THE_CHOSEN;
        } break;

        default: {
            SDL_assert(0);
        } break;
    }

    if (team_clan == TEAM_CLAN_RANDOM) {
        team_clan = Randomizer_Generate(8) + 1;
        ResourceManager_GetSettings()->SetNumericValue(menu_team_clan_setting[team], team_clan);
    }

    UnitsManager_TeamInfo[team].team_clan = team_clan;
    team_units->ClearComplexes();
    team_units->Init();

    auto clans = ResourceManager_GetClans();
    const auto clan_id = ResourceManager_GetClanID(static_cast<TeamClanType>(team_clan));

    for (int32_t i = UNIT_START; i < UNIT_END; ++i) {
        unit_values = new (std::nothrow) UnitValues(*team_units->GetBaseUnitValues(i));

        ResourceManager_SetClanUpgradesFromClans(clan_id, static_cast<ResourceID>(i), &*unit_values);
        team_units->SetBaseUnitValues(i, *unit_values);
        team_units->SetCurrentUnitValues(i, *unit_values);
    }
}

static bool ResourceManager_IsStealthSeaDetector(const UnitInfo* unit) {
    return Access_IsStealthSeaDetector(unit->GetUnitType());
}

static bool ResourceManager_IsStealthLandDetector(const UnitInfo* unit) {
    return Access_IsStealthLandDetector(unit->GetUnitType());
}

void ResourceManager_InitHeatMaps(uint16_t team) {
    if (UnitsManager_TeamInfo[team].team_type) {
        HeatMapCallouts callouts;

        callouts.on_cell_revealed = Access_OnCellRevealed;
        callouts.on_cell_hidden = Access_OnCellHidden;
        callouts.on_sea_revealed = Access_OnSeaStealthRevealed;
        callouts.on_land_revealed = Access_OnLandStealthRevealed;

        UnitsManager_TeamInfo[team].heat_map =
            std::make_unique<HeatMap>(ResourceManager_MapSize.x, ResourceManager_MapSize.y, team,
                                      ResourceManager_IsStealthSeaDetector, ResourceManager_IsStealthLandDetector,
                                      callouts);

    } else {
        UnitsManager_TeamInfo[team].heat_map.reset();
    }
}

void ResourceManager_InitTeamInfo() {
    for (int32_t i = PLAYER_TEAM_RED; i < PLAYER_TEAM_MAX; ++i) {
        UnitsManager_TeamMissionSupplies[i].units.Clear();
        UnitsManager_TeamInfo[i].Reset();

        if (i < PLAYER_TEAM_MAX - 1) {
            UnitsManager_TeamInfo[i].team_type =
                ResourceManager_GetSettings()->GetNumericValue(menu_team_player_setting[i]);
            UnitsManager_TeamInfo[i].team_clan =
                ResourceManager_GetSettings()->GetNumericValue(menu_team_clan_setting[i]);

        } else {
            UnitsManager_TeamInfo[i].team_type = TEAM_TYPE_NONE;
            UnitsManager_TeamInfo[i].team_clan = TEAM_CLAN_RANDOM;
        }
    }

    UnitsManager_UnitIdCounter = 0;

    ResourceManager_TeamUnitsRed.ClearComplexes();
    ResourceManager_TeamUnitsGreen.ClearComplexes();
    ResourceManager_TeamUnitsBlue.ClearComplexes();
    ResourceManager_TeamUnitsGray.ClearComplexes();
    ResourceManager_TeamUnitsDerelict.ClearComplexes();

    UnitsManager_TeamInfo[PLAYER_TEAM_RED].team_units = &ResourceManager_TeamUnitsRed;
    UnitsManager_TeamInfo[PLAYER_TEAM_GREEN].team_units = &ResourceManager_TeamUnitsGreen;
    UnitsManager_TeamInfo[PLAYER_TEAM_BLUE].team_units = &ResourceManager_TeamUnitsBlue;
    UnitsManager_TeamInfo[PLAYER_TEAM_GRAY].team_units = &ResourceManager_TeamUnitsGray;
    UnitsManager_TeamInfo[PLAYER_TEAM_ALIEN].team_units = &ResourceManager_TeamUnitsDerelict;

    MessageManager_ClearMessageLogs();
}

uint8_t* ResourceManager_GetBuffer(ResourceID id) {
    return id == INVALID_ID ? nullptr : ResourceManager_ResMetaTable[id].resource_buffer;
}

SDL_AssertState SDLCALL ResourceManager_AssertionHandler(const SDL_AssertData* data, void* userdata) {
    SDL_AssertState result;

    const auto caption =
        std::format("Assertion failure at {} ({}:{}), triggered {} {}: '{}'.\n", data->function, data->filename,
                    data->linenum, data->trigger_count, (data->trigger_count == 1) ? "time" : "times", data->condition);

    /* Record the assertion before anything else. The popup shows it, but without this the log
     * file never says why the process died.
     */
    SDL_Log("%s", caption.c_str());

    if (std::this_thread::get_id() == ResourceManager_MainThreadID) {
        result = static_cast<SDL_AssertState>(AssertMenu(caption.c_str()).Run());

    } else {
        /* AssertMenu draws a GNW popup and pumps input, which only the main thread may do.
         * Path searches run on a worker thread, so abort outright rather than hang or die
         * inside the handler before the log below is written.
         */
        result = SDL_ASSERTION_ABORT;
    }

    if (result == SDL_ASSERTION_BREAK || result == SDL_ASSERTION_ABORT) {
        ResourceManager_LogOutputFlush();
    }

    return result;
}

void ResourceManager_InitLogFile() {
    auto filepath = (ResourceManager_FilePathGamePref / "stdout.txt").lexically_normal();
    std::error_code ec;

    ResourceManager_MainThreadID = std::this_thread::get_id();
    const auto size = std::filesystem::file_size(filepath, ec);
    const bool truncate = ec || size >= ResourceManager_LogFileSizeLimit;

    ResourceManager_LogFile = std::make_unique<std::ofstream>(filepath.string().c_str(),
                                                              truncate ? std::ofstream::trunc : std::ofstream::app);

    if (ResourceManager_LogFile && ResourceManager_LogFile->is_open()) {
        /* The log has to survive abort() from a failed assertion, which neither flushes stream
         * buffers nor runs static destructors. Unit buffering costs nothing here because only
         * explicit SDL_Log() calls reach this stream.
         */
        ResourceManager_LogFile->setf(std::ios::unitbuf);
    }
}

void ResourceManager_InitCrashReporter() {
    if (!CrashReporter_Init(ResourceManager_FilePathGamePref)) {
        return;
    }

    CrashContext_Register();

    SDL_Log("=== M.A.X. Port session start ===\n%s", CrashReporter_GetSystemInfo());
    SDL_Log("Crash reports   : %s", CrashReporter_GetReportPath().string().c_str());
}

void ResourceManager_LogOutputHandler(void* userdata, int category, SDL_LogPriority priority, const char* message) {
    /* SDL_Log() may be called from any thread, so the stream is created up front by
     * ResourceManager_InitLogFile() and every write is serialized.
     */
    if (!ResourceManager_LogFile) {
        return;
    }

    std::lock_guard<std::mutex> lock(ResourceManager_LogMutex);

    if (ResourceManager_LogFile->is_open()) {
        *ResourceManager_LogFile << message << '\n';
    }
}

void ResourceManager_LogOutputFlush() {
    if (!ResourceManager_LogFile) {
        return;
    }

    std::lock_guard<std::mutex> lock(ResourceManager_LogMutex);

    if (ResourceManager_LogFile->is_open()) {
        ResourceManager_LogFile->flush();
    }
}

void ResourceManager_InitAiLog() {
#if !defined(NDEBUG)
    /* the setting starts in the task log mode of the in game toggle, so the task debug info is on as well */
    if (ResourceManager_GetSettings()->GetNumericValue("log_file_debug")) {
        TaskDebugger_EnableTaskLog();
    }
#endif /* !defined(NDEBUG) */
}

std::string ResourceManager_Sha256(const ResourceID world) {
    constexpr size_t BLOCK_SIZE{4096};

    auto fp{ResourceManager_OpenFileResource(static_cast<ResourceID>(world), ResourceType_GameData)};
    char hex_digest[SHA256_DIGEST_SIZE * 2 + sizeof('\0')];
    uint8_t data[BLOCK_SIZE];
    uint8_t digest[SHA256_DIGEST_SIZE];
    sha256_ctx ctx;
    size_t data_read;

    if (!fp) {
        ResourceManager_ExitGame(EXIT_CODE_WRL_FILE_OPEN_ERROR);
    }

    sha256_init(&ctx);

    while ((data_read = fread(data, sizeof(uint8_t), sizeof(data), fp)) != 0) {
        sha256_update(&ctx, data, data_read);
    }

    sha256_final(&ctx, digest);

    for (size_t i = 0; i < sizeof(digest); ++i) {
        sprintf(hex_digest + (i * 2), "%02x", digest[i]);
    }

    hex_digest[sizeof(hex_digest) - 1] = '\0';

    fclose(fp);

    return hex_digest;
}

void Resourcemanager_InitLocale() {
    auto locales = SDL_GetPreferredLocales(NULL);

    if (locales) {
        for (int i = 0; locales[i]; ++i) {
            if (locales[i]->language && locales[i]->country) {
                ResourceManager_SystemLocale = std::format("{}-{}", locales[i]->language, locales[i]->country);

                break;
            }
        }

        SDL_free(locales);
    }
}

void ResourceManager_InitLanguageManager() {
    std::filesystem::path path{"./"};

    if (!ResourceManager_GetBasePath(path)) {
        ResourceManager_ShowMessage(SDL_MESSAGEBOX_ERROR, "M.A.X. Error",
                                    "Failed to obtain application base directory.");
        exit(EXIT_FAILURE);
    }

    ResourceManager_LanguageManager = std::make_shared<Language>();
    if (ResourceManager_LanguageManager &&
        ResourceManager_LanguageManager->LoadFile((path / "language.json").lexically_normal().string())) {
        ResourceManager_LanguageManager->SetLanguage(ResourceManager_GetSystemLocale());

    } else {
        ResourceManager_ShowMessage(SDL_MESSAGEBOX_ERROR, "M.A.X. Error", "Failed to load `language.json` asset.");
        exit(EXIT_FAILURE);
    }
}

std::string& ResourceManager_GetSystemLocale() { return ResourceManager_SystemLocale; }

void ResourceManager_SetSystemLocale(const std::string locale) { ResourceManager_SystemLocale = locale; }

const std::string& ResourceManager_GetLanguageEntry(const uint32_t key) {
    SDL_assert(ResourceManager_LanguageManager);

    return ResourceManager_LanguageManager->GetEntry(key);
}

void ResourceManager_InitHelpManager() {
    const auto path = ResourceManager_FilePathGameBase / "help.json";

    ResourceManager_HelpManager = std::make_shared<Help>();
    (void)ResourceManager_HelpManager->LoadFile(path.lexically_normal().string());
    ResourceManager_HelpManager->SetLanguage(ResourceManager_GetSystemLocale());
}

std::string ResourceManager_GetHelpEntry(const std::string& section, const int32_t position_x,
                                         const int32_t position_y) {
    std::string result;

    if (ResourceManager_HelpManager) {
        (void)ResourceManager_HelpManager->GetEntry(section, position_x, position_y, result);
    }

    return result;
}

void ResourceManager_InitMissionManager() {
    ResourceManager_MissionManager = std::make_shared<MissionManager>();

    ResourceManager_MissionManager->SetLanguage(ResourceManager_SystemLocale);
}

void ResourceManager_InitUnitAttributes() {
    ResourceManager_UnitAttributes = std::make_shared<Attributes>();

    if (ResourceManager_UnitAttributes && ResourceManager_UnitAttributes->LoadResource()) {
    } else {
        SDL_Log("Warning: Failed to load unit attributes definitions.");
    }
}

void ResourceManager_InitClans() {
    ResourceManager_Clans = std::make_shared<Clans>();

    if (ResourceManager_Clans && ResourceManager_Clans->LoadResource()) {
    } else {
        SDL_Log("Warning: Failed to load clans definitions.");
    }
}

void ResourceManager_InitSettings() {
    ResourceManager_Settings = std::make_shared<Settings>();

    if (ResourceManager_Settings && ResourceManager_Settings->Load()) {
        // If settings.json didn't exist, save defaults to create it with all settings (including debug)
        std::filesystem::path settings_path = ResourceManager_FilePathGamePref / "settings.json";
        std::error_code ec;
        if (!std::filesystem::exists(settings_path, ec) || ec) {
            if (!ResourceManager_Settings->Save()) {
                SDL_Log("Warning: Failed to create default settings file.");
            }
        }

        Headless_ApplySettings();

    } else {
        ResourceManager_ShowMessage(SDL_MESSAGEBOX_ERROR, _(cf05), "Failed to load settings definitions.");
        exit(EXIT_FAILURE);
    }
}

void ResourceManager_InitUnits() {
    ResourceManager_Units = std::make_unique<Units>();

    if (ResourceManager_Units && ResourceManager_Units->LoadResource()) {
    } else {
        SDL_Log("Warning: Failed to load unit definitions.");
    }
}

void ResourceManager_InitPathsManager() { ResourceManager_PathsManager = std::make_unique<PathsManager>(); }

PathsManager& ResourceManager_GetPathsManager() { return *ResourceManager_PathsManager; }

void ResourceManager_InitSoundManager() { ResourceManager_SoundManager = std::make_unique<SoundManager>(); }

void ResourceManager_DeinitSoundManager() { ResourceManager_SoundManager.reset(); }

SoundManager& ResourceManager_GetSoundManager() { return *ResourceManager_SoundManager; }

std::shared_ptr<Clans> ResourceManager_GetClans() { return ResourceManager_Clans; }

std::shared_ptr<Settings> ResourceManager_GetSettings() { return ResourceManager_Settings; }

Unit& ResourceManager_GetUnit(const ResourceID unit_type) {
    SDL_assert(ResourceManager_Units);
    const char* unit_id = ResourceManager_GetResourceID(unit_type);
    Unit* unit = ResourceManager_Units->GetUnit(unit_id);
    SDL_assert(unit);
    return *unit;
}

Units& ResourceManager_GetUnits() { return *ResourceManager_Units; }

void ResourceManager_ResetUnitsSprites() {
    for (auto [unit_id, unit] : ResourceManager_GetUnits()) {
        unit.SetSpriteData(nullptr);
        unit.SetShadowData(nullptr);
    }
}

TeamClanType ResourceManager_GetClanID(const std::string clan_id) {
    return ResourceManager_ClansLutStringKey.at(clan_id);
}

std::string ResourceManager_GetClanID(const TeamClanType clan_id) {
    return ResourceManager_ClansLutEnumKey.at(clan_id);
}

[[nodiscard]] bool ResourceManager_GetUnitAttributes(const uint32_t index, UnitAttributes* const attributes) {
    SDL_assert(ResourceManager_UnitAttributes);
    return ResourceManager_UnitAttributes->GetUnitAttributes(
        ResourceManager_GetResourceID(static_cast<ResourceID>(index)), attributes);
}

std::shared_ptr<MissionManager> ResourceManager_GetMissionManager() { return ResourceManager_MissionManager; }

std::vector<std::filesystem::path> ResourceManager_GetFileList(const std::filesystem::path& folder,
                                                               const std::string& extension) {
    std::vector<std::filesystem::path> file_list;

    for (const auto& entry : std::filesystem::directory_iterator(folder)) {
        if (entry.is_regular_file()) {
            auto file_extension = entry.path().extension().string();

            file_extension = utf8_tolower_str(file_extension);

            if (file_extension == extension) {
                file_list.push_back(std::filesystem::path(entry.path()).lexically_normal());
            }
        }
    }

    return file_list;
}

World* ResourceManager_GetActiveWorld() { return ResourceManager_ActiveWorld.get(); }
