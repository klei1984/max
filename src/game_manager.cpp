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

#include "game_manager.hpp"

#include <SDL3/SDL.h>

#include <algorithm>
#include <ctime>
#include <format>
#include <vector>

#include "access.hpp"
#include "ai.hpp"
#include "ailog.hpp"
#include "aiplayer.hpp"
#include "buildmenu.hpp"
#include "cargomenu.hpp"
#include "chatmenu.hpp"
#include "cursor.hpp"
#include "drawmap.hpp"
#include "flicsmgr.hpp"
#include "frame.hpp"
#include "gfx.hpp"
#include "hash.hpp"
#include "headless.hpp"
#include "helpmenu.hpp"
#include "language.hpp"
#include "menu.hpp"
#include "menulandingsequence.hpp"
#include "message_manager.hpp"
#include "missionmanager.hpp"
#include "mouseevent.hpp"
#include "movie.hpp"
#include "order_gate.hpp"
#include "order_log.hpp"
#include "pacing.hpp"
#include "paths.hpp"
#include "paths_manager.hpp"
#include "production_manager.hpp"
#include "quickbuild.hpp"
#include "randomizer.hpp"
#include "remote.hpp"
#include "reportmenu.hpp"
#include "reportstats.hpp"
#include "researchmenu.hpp"
#include "resource_allocator.hpp"
#include "resource_manager.hpp"
#include "saveloadmenu.hpp"
#include "settings.hpp"
#include "sound_manager.hpp"
#include "survey.hpp"
#include "tacticaloverlay.hpp"
#include "task_manager.hpp"
#include "taskdebugger.hpp"
#include "text.hpp"
#include "ticktimer.hpp"
#include "transfermenu.hpp"
#include "units_manager.hpp"
#include "unitstats.hpp"
#include "window_manager.hpp"
#include "world.hpp"

#define MENU_GUI_ITEM_DEF(id, gfx, label, button, state, sfx) {(id), (gfx), (label), (button), (state), (sfx)}

#define MENU_DISPLAY_CONTROL_DEF(wid, rid, u1, button, u2, u3, image) \
    {(wid), (rid), (u1), (button), (u2), (u3), (image)}

#define COLOR_CYCLE_DATA(arg1, arg2, arg3, arg4, arg5) {(arg1), (arg2), (arg3), (arg4), (arg5)}

#define MENU_GUI_ITEM_FILES_BUTTON 0
#define MENU_GUI_ITEM_PREFS_BUTTON 1
#define MENU_GUI_ITEM_PLAY_BUTTON 2
#define MENU_GUI_ITEM_PAUSE_BUTTON 3
#define MENU_GUI_ITEM_CENTER_BUTTON 4
#define MENU_GUI_ITEM_PREV_BUTTON 5
#define MENU_GUI_ITEM_DONE_BUTTON 6
#define MENU_GUI_ITEM_NEXT_BUTTON 7
#define MENU_GUI_ITEM_HELP_BUTTON 8
#define MENU_GUI_ITEM_REPORTS_BUTTON 9
#define MENU_GUI_ITEM_CHAT_BUTTON 10
#define MENU_GUI_ITEM_SURVEY_BUTTON 11
#define MENU_GUI_ITEM_STATUS_BUTTON 12
#define MENU_GUI_ITEM_COLORS_BUTTON 13
#define MENU_GUI_ITEM_HITS_BUTTON 14
#define MENU_GUI_ITEM_AMMO_BUTTON 15
#define MENU_GUI_ITEM_RANGE_BUTTON 16
#define MENU_GUI_ITEM_SCAN_BUTTON 17
#define MENU_GUI_ITEM_GRID_BUTTON 18
#define MENU_GUI_ITEM_NAMES_BUTTON 19
#define MENU_GUI_ITEM_LOCK_BUTTON 20
#define MENU_GUI_ITEM_2X_MINIMAP_BUTTON 21
#define MENU_GUI_ITEM_TNT_MINIMAP_BUTTON 22
#define MENU_GUI_ITEM_ENDTURN_BUTTON 23

#define MENU_DISPLAY_CONTROL_COORDINATES 0
#define MENU_DISPLAY_CONTROL_UNIT_DESCRIPTION 1
#define MENU_DISPLAY_CONTROL_TURN_COUNTER 2
#define MENU_DISPLAY_CONTROL_TURN_TIMER 3
#define MENU_DISPLAY_CONTROL_CORNER_FLIC 4
#define MENU_DISPLAY_CONTROL_STAT_WINDOW 5

struct MenuGuiItem {
    uint8_t wid;
    ResourceID gfx;
    const char* label;
    Button* button;
    bool disabled;
    ResourceID sfx;
};

struct MenuDisplayControl {
    uint8_t window_id;
    ResourceID resource_id;
    void* unknown_1;
    Button* button;
    char unknown_2;
    ResourceID unknown_3;
    Image* image;
};

const char* const GameManager_CheatCodes[CHEAT_CODE_COUNT] = {"[MAXSPY]", "[MAXSURVEY]", "[MAXSTORAGE]", "[MAXAMMO]",
                                                              "[MAXSUPER]"};

const ResourceID GameManager_AlienBuildings[] = {SHIELDGN, SUPRTPLT, RECCENTR};

const ResourceID GameManager_AlienUnits[] = {ALNTANK, ALNASGUN, ALNPLANE};

int32_t ini_setting_victory_type;
int32_t ini_setting_victory_limit;

uint8_t GameManager_MouseButtons;
uint8_t GameManager_ActiveWindow;
int32_t GameManager_MouseX;
int32_t GameManager_MouseY;
Point GameManager_MousePosition;
Point GameManager_LastMousePosition;
Point GameManager_LastMinimapPosition;
bool GameManager_IsActiveMapPositionDisplay;
Point GameManager_MousePosition2;
Point GameManager_ScaledMousePosition;
Rect GameManager_MultiSelectBounds;
UnitInfo* GameManager_Unit;

Rect GameManager_MapView;
Rect GameManager_MapWindowDrawBounds;
SmartPointer<UnitInfo> GameManager_SelectedUnit;
SmartPointer<UnitInfo> GameManager_TempTape;
SmartPointer<UnitInfo> GameManager_UnknownUnit3;
SmartPointer<UnitInfo> GameManager_UnitUnderMouseCursor;
Image* GameManager_TurnTimerImageNormal;
Image* GameManager_TurnTimerImageScaled;
Point GameManager_MapViewCenter;
Point GameManager_GridCenterOffset;
Point GameManager_SpottedEnemyPosition;
SmartList<UnitInfo> GameManager_LockedUnits;
int32_t GameManager_TurnCounter;
uint32_t GameManager_ArrowKeyFlags;
int32_t GameManager_TurnTimerValue;

// the longest turn of computers alone in seconds of the game, several times what the largest armies need
int32_t GameManager_DemoTurnTime = 3600;

// the ticks played since they were last taken off the turn timer
static int32_t GameManager_TurnTimerTicks;

uint64_t GameManager_FlicFrameTimeStamp;
bool GameManager_MaxSpy;
int32_t GameManager_HumanPlayerCount;
bool GameManager_RequestMenuExit;
bool GameManager_IsMapInitialized;
bool GameManager_DemoMode;
bool GameManager_IsCheater;
bool GameManager_AllVisible;
bool GameManager_RealTime;
bool GameManager_PlayScenarioIntro = true;

bool GameManager_DisableMapRendering;

bool GameManager_DisplayButtonLock;
bool GameManager_DisplayButtonScan;
bool GameManager_DisplayButtonRange;
bool GameManager_DisplayButtonGrid;
bool GameManager_DisplayButtonSurvey;
bool GameManager_DisplayButtonStatus;
bool GameManager_DisplayButtonColors;
bool GameManager_DisplayButtonHits;
bool GameManager_DisplayButtonAmmo;
bool GameManager_DisplayButtonNames;
bool GameManager_DisplayButtonMinimap2x;
bool GameManager_DisplayButtonMinimapTnt;

bool GameManager_SiteSelectReleaseEvent;
bool GameManager_WrapUpGame;
bool GameManager_IsTurnTimerActive;
uint8_t GameManager_RenderState;
bool GameManager_RenderEnable;
bool GameManager_PlayFlic;
bool GameManager_Progress1;
bool GameManager_Progress2;
bool GameManager_MaxSurvey;
bool GameManager_IsMainMenuEnabled;
bool GameManager_IsCtrlKeyPressed;
bool GameManager_IsShiftKeyPressed;
bool GameManager_DisplayControlsInitialized;
bool GameManager_RenderFlag1;
bool GameManager_RenderMinimapDisplay;
bool GameManager_RenderFlag2;

/* the running game wrote the auto-save, the file a desync restart loads */
static bool GameManager_AutoSaveWritten;

Button* Gamemanager_FlicButton;

uint8_t GameManager_CheaterTeam;
std::string GameManager_TextInput;

uint8_t GameManager_PlayerTeam;
uint8_t GameManager_GameState;
uint8_t GameManager_ActiveTurnTeam;
uint8_t GameManager_MarkerColor = 0xFF;
uint8_t GameManager_PlayMode;
bool GameManager_FastMovement;
uint16_t GameManager_MultiChatTargets[PLAYER_TEAM_MAX - 1];

#if !defined(NDEBUG)
static bool GameManager_TimerMode{true};
static uint64_t GameManager_TimerModeRenderTimeStamp;
static bool GameManager_RedrawsWholeMap;
#endif /* !defined(NDEBUG) */

uint32_t GameManager_LastZoomLevel;

static Point GameManager_GridOffset;
static int32_t GameManager_QuickScroll;
static float GameManager_GridStepLevel;
static int32_t GameManager_GridStepOffset;

MenuLandingSequence GameManager_LandingSequence;

struct MenuFlic {
    WindowInfo sw;
    WindowInfo dw;
    Flic* flc;
    int32_t text_height;
};

static struct MenuGuiItem GameManager_MenuItems[] = {
    MENU_GUI_ITEM_DEF(WINDOW_FILES_BUTTON, FILES_OF, nullptr, nullptr, false, MENUOP),
    MENU_GUI_ITEM_DEF(WINDOW_PREFS_BUTTON, PREF_OFF, nullptr, nullptr, false, MENUOP),
    MENU_GUI_ITEM_DEF(WINDOW_PLAY_BUTTON, PLAY_OF, nullptr, nullptr, false, MENUOP),
    MENU_GUI_ITEM_DEF(WINDOW_PAUSE_BUTTON, PAUSE_OF, nullptr, nullptr, false, MENUOP),
    MENU_GUI_ITEM_DEF(WINDOW_CENTER_BUTTON, FIND_OFF, nullptr, nullptr, false, MENUOP),
    MENU_GUI_ITEM_DEF(WINDOW_PRE_BUTTON, PREV_OF, nullptr, nullptr, false, MENUOP),
    MENU_GUI_ITEM_DEF(WINDOW_DONE_BUTTON, UDONE_OF, nullptr, nullptr, false, MENUOP),
    MENU_GUI_ITEM_DEF(WINDOW_NXT_BUTTON, NEXT_OF, nullptr, nullptr, false, MENUOP),
    MENU_GUI_ITEM_DEF(WINDOW_HELP_BUTTON, HELP_OF, nullptr, nullptr, false, MENUOP),
    MENU_GUI_ITEM_DEF(WINDOW_REPORTS_BUTTON, REPT_OFF, nullptr, nullptr, false, MENUOP),
    MENU_GUI_ITEM_DEF(WINDOW_CHAT_BUTTON, CHAT_OFF, nullptr, nullptr, false, MENUOP),
    MENU_GUI_ITEM_DEF(WINDOW_SURVEY_BUTTON, SURV_OFF, nullptr, nullptr, false, ISURV0),
    MENU_GUI_ITEM_DEF(WINDOW_STATUS_BUTTON, STAT_OFF, nullptr, nullptr, false, ISTAT0),
    MENU_GUI_ITEM_DEF(WINDOW_COLORS_BUTTON, COLOR_OF, nullptr, nullptr, false, ICOLO0),
    MENU_GUI_ITEM_DEF(WINDOW_HITS_BUTTON, HITS_OF, nullptr, nullptr, false, IHITS0),
    MENU_GUI_ITEM_DEF(WINDOW_AMMO_BUTTON, AMMO_OF, nullptr, nullptr, false, IAMMO0),
    MENU_GUI_ITEM_DEF(WINDOW_RANGE_BUTTON, RANG_OFF, nullptr, nullptr, false, IRANG0),
    MENU_GUI_ITEM_DEF(WINDOW_SCAN_BUTTON, VISN_OFF, nullptr, nullptr, false, IVISI0),
    MENU_GUI_ITEM_DEF(WINDOW_GRID_BUTTON, GRID_OFF, nullptr, nullptr, false, IGRID0),
    MENU_GUI_ITEM_DEF(WINDOW_NAME_BUTTON, NAMES_UP, nullptr, nullptr, false, INAME0),
    MENU_GUI_ITEM_DEF(WINDOW_LOCK_BUTTON, LOCK_OF, nullptr, nullptr, false, MENUOP),
    MENU_GUI_ITEM_DEF(WINDOW_2X_MINIMAP, MIN2X_OF, nullptr, nullptr, false, MENUOP),
    MENU_GUI_ITEM_DEF(WINDOW_TNT_MINIMAP, MINFL_OF, nullptr, nullptr, false, MENUOP),
    MENU_GUI_ITEM_DEF(WINDOW_ENDTURN_BUTTON, ENDTRN_U, nullptr, nullptr, false, MENUOP),
};

static Point GameManager_MenuItemLabelOffsets[] = {
    {0, 2}, {0, 2}, {0, 0}, {0, 0}, {0, 0}, {-10, 2}, {0, 3}, {10, 2}, {0, 0}, {0, 3}, {0, 3}, {2, 2},
    {2, 2}, {2, 4}, {2, 2}, {2, 2}, {2, 4}, {2, 2},   {2, 2}, {2, 4},  {0, 0}, {0, 0}, {0, 0}, {0, 0},
};

static struct MenuDisplayControl GameManager_MenuDisplayControls[] = {
    MENU_DISPLAY_CONTROL_DEF(WINDOW_COORDINATES_DISPLAY, XYPOS, 0, 0, 0, INVALID_ID, nullptr),
    MENU_DISPLAY_CONTROL_DEF(WINDOW_UNIT_DESCRIPTION_DISPLAY, UNITNAME, 0, 0, 0, INVALID_ID, nullptr),
    MENU_DISPLAY_CONTROL_DEF(WINDOW_TURN_COUNTER_DISPLAY, TURNS, 0, 0, 0, INVALID_ID, nullptr),
    MENU_DISPLAY_CONTROL_DEF(WINDOW_TURN_TIMER_DISPLAY, TIMER, 0, 0, 0, INVALID_ID, nullptr),
    MENU_DISPLAY_CONTROL_DEF(WINDOW_CORNER_FLIC, INVALID_ID, 0, 0, 0, INVALID_ID, nullptr),
    MENU_DISPLAY_CONTROL_DEF(WINDOW_STAT_WINDOW, INVALID_ID, 0, 0, 0, INVALID_ID, nullptr),
};

struct PopupButtons GameManager_PopupButtons;

static uint64_t GameManager_NotifyTimeout;
static struct MenuFlic GameManager_Flic;
static TextEdit* GameManager_TextEditUnitName;
static std::string GameManager_UnitName;
static bool GameManager_UpdateFlag;
static uint64_t GameManager_MarkerColorUpdateTimestamp = 0;
static bool GameManager_IsSurveyorSelected;

/* the zones of the landing site that a player chooses, drawn as two rings around its cell */
static Point GameManager_SiteCell;
static int32_t GameManager_SiteExclusionRadius;
static int32_t GameManager_SiteProximityRadius;

/* the computers of a new game and those of them that have found a landing site */
static int32_t GameManager_ComputerCount;
static int32_t GameManager_LandedComputerCount;

static uint64_t GameManager_ScrollTimeStamp;
static float GameManager_ScrollRateLimit = 1.0f;
static float GameManager_ScrollRate;

static bool GameManager_PlayerMissionSetup(uint16_t team);
static void GameManager_DrawSelectSiteMessage(uint16_t team);
static bool GameManager_SelectSite(uint16_t team);
static void GameManager_InitMap();
static void GameManager_GameSetup(int32_t game_state);
static void GameManager_LogGameStart();
static void GameManager_GameLoopCleanup();
static uint16_t GameManager_EvaluateWinner();
static void GameManager_AnnounceWinner(uint16_t team);
static void GameManager_DrawTurnCounter(int32_t turn_count);
static void GameManager_DrawTimer(const char* text, int32_t color);
static bool GameManager_ProcessTextInput(int32_t key);
static bool GameManager_DebugDelayedEndTurn(SmartList<UnitInfo>& units);
static void GameManager_ProcessKey();
static int32_t GameManager_GetBuilderUnitCursor(UnitInfo* unit1, int32_t grid_x, int32_t grid_y, UnitInfo* unit2);
static int32_t GameManager_GetAirUnitCursor(UnitInfo* unit1, int32_t grid_x, int32_t grid_y, UnitInfo* unit2);
static bool GameManager_IsActivationAdmitted(UnitInfo* unit);
static UnitInfo* GameManager_GetTransferPartner(UnitInfo* unit, UnitInfo* chosen_unit);
static int32_t GameManager_GetUnitActionCursor(UnitInfo* unit1, int32_t grid_x, int32_t grid_y, UnitInfo* unit2);
static bool GameManager_IsValidTransferTarget(UnitInfo* unit1, UnitInfo* unit2);
static void GameManager_SetUnitOrder(const UnitOrderType, const UnitOrderStateType state, UnitInfo* unit,
                                     int32_t grid_x, int32_t grid_y, const UnitInfo::OrderContext& context = {});
static bool GameManager_IsValidStealTarget(UnitInfo* unit1, UnitInfo* unit2);
static bool GameManager_IsValidDisableTarget(UnitInfo* unit1, UnitInfo* unit2);
static int32_t GameManager_GetMilitaryCursor(UnitInfo* unit, int32_t grid_x, int32_t grid_y);
static void GameManager_UnitSelectOther(UnitInfo* unit1, UnitInfo* unit2, int32_t grid_x, int32_t grid_y);
static void GameManager_UnitSelect(UnitInfo* unit);
static void GameManager_SelectCellUnit(UnitInfo* selected, int32_t grid_x, int32_t grid_y);
static void GameManager_ClickUnit(UnitInfo* unit1, UnitInfo* unit2, int32_t grid_x, int32_t grid_y);
static bool GameManager_UpdateSelection(UnitInfo* unit1, UnitInfo* unit2, int32_t grid_x, int32_t grid_y);
static void GameManager_SetGridOffset(int32_t grid_x_offset, int32_t grid_y_offset);
static void GameManager_ProcessInput();
static bool GameManager_CargoSelection(uint16_t team);
static void GameManager_UpdateTurnTimer(bool mode, int32_t turn_time);
static void GameManager_DrawDisplayPanel(int32_t control_id, const char* text, int32_t color, int32_t ulx = 0);
static void GameManager_DrawUnitDescription(UnitInfo* unit);
static void GameManager_ProgressBuildState(uint16_t team);
static void GameManager_UpdateGuiControl(uint16_t team);
static uint16_t GameManager_GetCrc16(uint16_t data, uint16_t crc_checksum);
static uint16_t GameManager_GetUnitListChecksum(SmartList<UnitInfo>* units, uint16_t team, uint16_t crc_checksum);
static bool GameManager_CheckDesync();
static void GameManager_UpdateGui(uint16_t team, int32_t game_state, bool enable_autosave);
static bool GameManager_AreTeamsFinishedTurn();
static void GameManager_ProgressTurn();
static void GameManager_ResetRenderState();
static bool GameManager_ProcessPopupMenuInput(int32_t key);
static void GameManager_PunishCheater();
static void GameManager_ProcessCheatCodes();
static void GameManager_AnnounceWinner(uint16_t team);
static void GameManager_UpdateScoreGraph();
static void GameManager_InitUnitsAndGameState();
static bool GameManager_InitGame();
static void GameManager_UpdateHumanPlayerCount();
static void GameManager_MenuAnimateDisplayControls();
static bool GameManager_InitPopupButtons(UnitInfo* unit);
static int32_t GameManager_GetPopupButtonGrowth(int32_t width);
static bool GameManager_IsPlayerTurn();
static bool GameManager_IsPlayerOrderAdmitted(UnitInfo* unit);
static bool GameManager_IsPopupAdmitted(UnitInfo* unit);
static bool GameManager_CanEndTurn(uint16_t team);
static void GameManager_UpdateGridCenterOffset(bool minimap_zoom_state);
static void GameManager_UpdatePanelButtons(uint16_t team);
static int32_t GameManager_GetMapViewStartLimit(int32_t map_pixels, int32_t window_pixels, int32_t view_pixels);
static int32_t GameManager_GetMapViewEnd(int32_t start, int32_t map_pixels, int32_t window_pixels, int32_t view_pixels);
static bool GameManager_ScrollMainMapView(int32_t& offset_x, int32_t& offset_y);
static bool GameManager_CenterMainMapView(int32_t ulx, int32_t uly);
static void GameManager_UpdateZoomSlider();
static void GameManager_SetPanelButtonState(int32_t item, bool rest_state);
static void GameManager_MenuClickLockButton(bool rest_state);
static void GameManager_MenuClickReportButton();
static void GameManager_MenuClickStatusButton(bool rest_state);
static void GameManager_MenuClickRangeButton(bool rest_state);
static void GameManager_MenuClickColorsButton(bool rest_state);
static void GameManager_MenuClickHitsButton(bool rest_state);
static void GameManager_MenuClickNamesButton(bool rest_state);
static void GameManager_MenuClickAmmoButton(bool rest_state);
static void GameManager_MenuClickMinimap2xButton(bool rest_state);
static void GameManager_MenuClickMinimapTntButton(bool rest_state);
static void GameManager_MenuClickHelpButton();
static void GameManager_MenuClickPlayFlicButton();
static void GameManager_MenuClickPauseFlicButton();
static void GameManager_MenuClickFindButton();
static void GameManager_MenuClickScanButton(bool rest_state);
static void GameManager_MenuClickChatGoalButton();
static void GameManager_UpdateLanguage();
static void GameManager_MenuClickPreferencesButton();
static void GameManager_MenuClickFileButton(bool is_saving_allowed);
static void GameManager_MenuClickGridButton(bool rest_state);
static void GameManager_MenuClickEndTurnButton(bool rest_state);
static void GameManager_MenuClickSurveyButton(bool rest_state);

static void GameManager_SaveLoadGame(bool save_load_mode);
static void GameManager_MenuInitDisplayControls();
static void GameManager_DrawMouseCoordinates(int32_t x, int32_t y);
static bool GameManager_HandleProximityOverlaps();
static bool GameManager_IsValidStartingPosition(int32_t grid_x, int32_t grid_y);
static uint8_t GameManager_GetWindowCursor(int32_t grid_x, int32_t grid_y);
static void GameManager_PathBuild(UnitInfo* unit);
static void GameManager_ReloadUnit(UnitInfo* unit1, UnitInfo* unit2);
static void GameManager_RepairUnit(UnitInfo* unit1, UnitInfo* unit2);
static void GameManager_TransferCargo(UnitInfo* unit1, UnitInfo* unit2);
static void GameManager_StealUnit(UnitInfo* unit1, UnitInfo* unit2);
static void GameManager_DisableUnit(UnitInfo* unit1, UnitInfo* unit2);
static void GameManager_FindValidStartingPosition(Point* position);
static void GameManager_PopulateMapWithResources();
static bool GameManager_FindSpot(Point* point);
static void GameManager_SpawnAlienDerelicts(Point point, int32_t alien_unit_value);
static void GameManager_PopulateMapWithAlienUnits(int32_t alien_seperation, int32_t alien_unit_value);
static int32_t GameManager_GetStartUnitPrice(uint16_t team, uint32_t index);
static void GameManager_ProcessTeamMissionSupplyUnits(uint16_t team);
static void GameManager_FlicButtonRFunction(ButtonID bid, intptr_t value);
static void GameManager_DrawBuilderUnitStatusMessage(UnitInfo* unit);
static void GameManager_DrawDisabledUnitStatusMessage(UnitInfo* unit);
static void GameManager_PlayUnitStatusVoice(UnitInfo* unit);
static void GameManager_DrawUnitStatusMessage(UnitInfo* unit);
static void GameManager_MenuDeinitDisplayControls();
static void GameManager_SpawnNewUnits(uint16_t team, SmartList<UnitInfo>* units, uint32_t* counts);
static void GameManager_ReportNewUnitsMessage(uint32_t* counts);
static void GameManager_DrawProximityZones(int32_t grid_x, int32_t grid_y);
static int32_t GameManager_UpdateProximityState(uint16_t team);
static UnitInfo* GameManager_GetFirstRelevantUnit(uint16_t team);
static bool GameManager_IsUnitNextToPosition(UnitInfo* unit, int32_t grid_x, int32_t grid_y);
static bool GameManager_IsInteractable(UnitInfo* unit);
static void GameManager_DrawInfoDisplayRowIcons(uint8_t* buffer, int32_t full_width, int32_t width, int32_t height,
                                                ResourceID icon, int32_t current_value, int32_t base_value);
static void GameManager_DrawInfoDisplayRow(const char* label, int32_t window_id, ResourceID icon, int32_t current_value,
                                           int32_t base_value, int32_t factor);
static void GameManager_DrawInfoDisplayType2(UnitInfo* unit);
static void GameManager_DrawInfoDisplayType1(UnitInfo* unit);
static void GameManager_DrawInfoDisplayType3(UnitInfo* unit);
static bool GameManager_IsWaitingForComputers();
static bool GameManager_SyncTurnTimer();
static bool GameManager_IsTickDue();
static bool GameManager_IsTickRenderDue();
#if !defined(NDEBUG)
static void GameManager_ToggleTimerMode();
static void GameManager_ToggleWholeMapRedraw();
static void GameManager_LogTurnTimeout();
#endif /* !defined(NDEBUG) */
static void GameManager_MenuCreateFlic(ResourceID unit_type, int32_t ulx, int32_t uly);
static void GameManager_DrawFlic(Rect* bounds);
static void GameManager_AdvanceFlic();
static void GameManager_DrawCircle(UnitInfo* unit, WindowInfo* window, int32_t radius, int32_t color);
static void GameManager_DrawRing(WindowInfo* window, int32_t center_x, int32_t center_y, int32_t radius, int32_t color);
static void GameManager_RenderMap();
static void GameManager_UpdateProductions(uint16_t team, SmartList<UnitInfo>* units);
static void GameManager_ResupplyUnits(uint16_t team, SmartList<UnitInfo>* units);
static bool GameManager_IsEconomyOrderPending(uint16_t team);
static void GameManager_ManageEconomy(uint16_t team);
static Point GameManager_GetStartPositionMiningStation(uint16_t team);
static Point GameManager_GetStartingPositionPowerGenerator(Point point, uint16_t team);
static float GameManager_GetScrollRateLimit();
static float GameManager_UpdateScrollRateLimit();
static Point GameManager_GetMinimapPosition();
static void GameManager_TeamTurnTurnBased(int32_t& game_state);
static void GameManager_TeamTurnConcurrent(int32_t& game_state);
static bool GameManager_TeamTurnFinish(uint32_t turn_counter_session_start, uint16_t team_winner);
static void GameManager_RenderScanRangeIndicators();
static void GameManager_RenderSiteZones();
static void GameManager_RenderSurveyIndicator(DrawMapBuffer* drawmap);
static void GameManager_RenderMultiSelectIndicator();
static void GameManager_RenderMinimap();

void GameManager_TeamTurnTurnBased(int32_t& game_state) {
    bool enable_autosave;

    AILOG(log, "Turn based team turn.");

    enable_autosave = true;

    for (uint8_t team = (game_state == GAME_STATE_10_LOAD_GAME) ? GameManager_ActiveTurnTeam : PLAYER_TEAM_RED;
         team < PLAYER_TEAM_MAX - 1; ++team) {
        if (UnitsManager_TeamInfo[team].team_type != TEAM_TYPE_NONE &&
            UnitsManager_TeamInfo[team].team_type != TEAM_TYPE_ELIMINATED) {
            if (game_state != GAME_STATE_10_LOAD_GAME) {
                GameManager_ManageEconomy(team);
            }

            if (GameManager_DemoMode) {
                Access_UpdateMinimapFogOfWar(team, GameManager_AllVisible);

                GameManager_PlayerTeam = team;
            }

            UnitsManager_TeamInfo[team].finished_turn = false;

            GameManager_UpdateGui(team, game_state, enable_autosave);

            if (GameManager_GameState == GAME_STATE_10_LOAD_GAME) {
                game_state = GAME_STATE_10_LOAD_GAME;
                GameManager_GameState = GAME_STATE_8_IN_GAME;
                break;
            }

            if (GameManager_GameState != GAME_STATE_9_END_TURN) {
                break;
            }

            GameManager_ResetRenderState();

            while (Access_AreTaskEventsPending()) {
                GameManager_ProgressTurn();
            }

            GameManager_GuiSwitchTeam(GameManager_PlayerTeam);

            game_state = GAME_STATE_8_IN_GAME;
            enable_autosave = false;
        }
    }
}

void GameManager_TeamTurnConcurrent(int32_t& game_state) {
    AILOG(log, "Concurrent team turn.");

    if (Remote_IsNetworkGame) {
        Remote_WaitBeginTurnAcknowledge();
    }

    for (uint8_t team = PLAYER_TEAM_RED; team < PLAYER_TEAM_MAX - 1; ++team) {
        if (game_state != GAME_STATE_10_LOAD_GAME && UnitsManager_TeamInfo[team].team_type != TEAM_TYPE_NONE &&
            UnitsManager_TeamInfo[team].team_type != TEAM_TYPE_ELIMINATED) {
            GameManager_ManageEconomy(team);
        }
    }

    for (uint8_t team = PLAYER_TEAM_RED; team < PLAYER_TEAM_MAX - 1; ++team) {
        if (game_state != GAME_STATE_10_LOAD_GAME && GameManager_PlayerTeam != team &&
            (UnitsManager_TeamInfo[team].team_type == TEAM_TYPE_COMPUTER ||
             UnitsManager_TeamInfo[team].team_type == TEAM_TYPE_REMOTE)) {
            GameManager_ActiveTurnTeam = team;

            GameManager_ProgressBuildState(GameManager_ActiveTurnTeam);
        }
    }

    for (uint8_t team = PLAYER_TEAM_RED; team < PLAYER_TEAM_MAX - 1; ++team) {
        if (team != GameManager_PlayerTeam && UnitsManager_TeamInfo[team].team_type == TEAM_TYPE_COMPUTER) {
            Ai_BeginTurn(team);
        }
    }

    GameManager_UpdateGui(GameManager_PlayerTeam, game_state, true);

    AILOG_LOG(log, "Waiting for all teams to end turn.");

    GameManager_EnableMainMenu(nullptr);

    if (GameManager_GameState == GAME_STATE_9_END_TURN && !GameManager_AreTeamsFinishedTurn()) {
        if (Remote_IsNetworkGame) {
            MessageManager_DrawMessage(Message(0x758a), MESSAGE_BOX_INFO, MESSAGE_BOX_MODELESS);

        } else {
            MessageManager_DrawMessage(Message(0xc977), MESSAGE_BOX_INFO, MESSAGE_BOX_MODELESS);
        }

        while (GameManager_GameState == GAME_STATE_9_END_TURN && !GameManager_AreTeamsFinishedTurn()) {
            GameManager_ProgressTurn();
        }
    }

    if (GameManager_GameState == GAME_STATE_9_END_TURN) {
        GameManager_PlayMode = PLAY_MODE_UNKNOWN;

        GameManager_ResetRenderState();

        AILOG_LOG(log, "Waiting for units to finish moving.  Game status = {}.", GameManager_GameState);

        while (GameManager_GameState == GAME_STATE_9_END_TURN && Access_AreTaskEventsPending()) {
            GameManager_ProgressTurn();
        }

        if (Remote_IsNetworkGame) {
            if (ResourceManager_GetSettings()->GetNumericValue("log_file_debug")) {
                MessageManager_DrawMessage(Message(0x0d6b), MESSAGE_BOX_INFO, MESSAGE_BOX_MODELESS);
                Remote_AnalyzeDesync();
            }
        }
    }

    AILOG_LOG(log, "Getting ready for next turn.  Game status = {}.", GameManager_GameState);

    GameManager_PlayMode = PLAY_MODE_SIMULTANEOUS_MOVES;

    GameManager_GuiSwitchTeam(GameManager_PlayerTeam);

    if (GameManager_GameState == GAME_STATE_10_LOAD_GAME) {
        game_state = GAME_STATE_10_LOAD_GAME;
        GameManager_GameState = GAME_STATE_8_IN_GAME;

    } else if (GameManager_GameState == GAME_STATE_9_END_TURN) {
        game_state = GAME_STATE_8_IN_GAME;
    }
}

bool GameManager_TeamTurnFinish(uint32_t turn_counter_session_start, uint16_t team_winner) {
    bool result{false};

    if (GameManager_GameState == GAME_STATE_9_END_TURN) {
        AILOG(log, "End turn {}.", GameManager_TurnCounter);

        GameManager_GameState = GAME_STATE_8_IN_GAME;

        AILOG_LOG(log, "Checking victory conditions.");

        if (Headless_IsActive() ? Headless_FinishTurn(GameManager_TurnCounter)
                                : menu_check_end_game_conditions(GameManager_TurnCounter, turn_counter_session_start,
                                                                 GameManager_DemoMode)) {
            result = true;

        } else {
            for (uint8_t team = 0; team < PLAYER_TEAM_MAX - 1; ++team) {
                UnitsManager_TeamInfo[team].finished_turn = false;
            }

            GameManager_UpdateScoreGraph();

            ++GameManager_TurnCounter;

            GameManager_AnnounceWinner(team_winner);
        }
    }

    return result;
}

void GameManager_GameLoop(int32_t game_state) {
    uint32_t turn_counter_session_start;
    uint16_t team_winner;

    const auto mission_category = ResourceManager_GetMissionManager()->GetMission()->GetCategory();

    if (game_state == GAME_STATE_10_LOAD_GAME && mission_category == MISSION_CATEGORY_DEMO) {
        GameManager_DemoMode = true;

    } else {
        GameManager_DemoMode = false;
    }

    AILOG(log, "Main game loop start.");

    GameManager_AutoSaveWritten = false;

    GameManager_GameSetup(game_state);

    turn_counter_session_start = GameManager_TurnCounter;

    while (GameManager_GameState == GAME_STATE_8_IN_GAME) {
        team_winner = GameManager_EvaluateWinner();
        GameManager_DrawTurnCounter(GameManager_TurnCounter);

        if (GameManager_PlayMode == PLAY_MODE_SIMULTANEOUS_MOVES) {
            GameManager_TeamTurnConcurrent(game_state);

        } else {
            GameManager_TeamTurnTurnBased(game_state);
        }

        if (GameManager_TeamTurnFinish(turn_counter_session_start, team_winner)) {
            break;
        }
    }

    AILOG_LOG(log, "Main game loop end.");

    GameManager_GameLoopCleanup();

    if (GameManager_GameState == GAME_STATE_15_FATAL_ERROR) {
        ResourceManager_ExitGame(EXIT_CODE_THANKS);
    }

    ResourceManager_GetSoundManager().PlayMusic(MAIN_MSC, false);
}

void GameManager_UpdateDrawBounds() {
    Rect bounds;

    DrawMap_ClearDirtyZones();

    rect_init(&bounds, GameManager_MapWindowDrawBounds.ulx, GameManager_MapWindowDrawBounds.uly,
              GameManager_MapWindowDrawBounds.lrx + 1, GameManager_MapWindowDrawBounds.lry + 1);

    GameManager_RenderFlag2 = true;
    GameManager_RenderMinimapDisplay = true;
    GameManager_RenderFlag1 = true;

    Drawmap_UpdateDirtyZones(&bounds);
}

void GameManager_AddDrawBounds(Rect* bounds) {
    Rect new_bounds;

    rect_init(&new_bounds, bounds->ulx, bounds->uly, bounds->lrx + 1, bounds->lry + 1);

    Drawmap_UpdateDirtyZones(&new_bounds);

    GameManager_RenderFlag1 = true;
}

void GameManager_DeployUnit(uint16_t team, ResourceID unit_type, int32_t grid_x, int32_t grid_y) {
    SmartPointer<UnitInfo> unit;
    uint32_t flags;
    ResourceID slab_type;

    unit = UnitsManager_DeployUnit(unit_type, team, nullptr, grid_x, grid_y, 0);

    flags = unit->flags;

    QuickBuild_UpdateAmphibiousUnitImageBase(&*unit, Point(grid_x, grid_y));

    if ((flags & REQUIRES_SLAB) && Access_IsAnyLandPresent(grid_x, grid_y, flags)) {
        if (flags & BUILDING) {
            slab_type = LRGSLAB;

        } else {
            slab_type = SMLSLAB;
        }

        UnitsManager_DeployUnit(slab_type, team, nullptr, grid_x, grid_y,
                                Randomizer_Generate(ResourceManager_GetUnit(slab_type).GetFrameInfo().image_count));
    }

    if (unit_type == MININGST) {
        UnitsManager_SetInitialMining(&*unit, grid_x, grid_y);
    }

    if (unit->IsComplexMember()) {
        UnitsManager_UpdateConnectors(&*unit);
    }

    // Check for enemy mines at the deployment location
    Access_TriggerEnemyMine(team, grid_x, grid_y);

    // Update minimap fog of war if this is the player's team
    if (team == GameManager_PlayerTeam) {
        Access_UpdateMinimapFogOfWar(team, GameManager_AllVisible);
        GameManager_RenderMinimapDisplay = true;
    }
}

void GameManager_DrawUnitSelector(uint8_t* buffer, int32_t pitch, int32_t offsetx, int32_t height, int32_t offsety,
                                  int32_t bottom, int32_t item_height, int32_t top, int32_t scaling_factor,
                                  int32_t is_big_sprite, bool double_marker) {
    uint8_t color;
    int32_t loop_count;
    int32_t scaled_size2;
    int32_t size2;
    int32_t scaled_size1;
    int32_t size1;

    if (is_big_sprite) {
        size1 = 32;
    } else {
        size1 = 16;
    }

    scaled_size1 = (size1 * GFX_SCALE_DENOMINATOR) / scaling_factor;

    if (is_big_sprite) {
        size2 = 128;
    } else {
        size2 = 64;
    }

    scaled_size2 = (size2 * GFX_SCALE_DENOMINATOR) / scaling_factor - 2;

    if (double_marker) {
        loop_count = 3;
    } else {
        loop_count = 1;
    }

    if (double_marker) {
        color = GameManager_MarkerColor;
    } else {
        color = 0xFF;
    }

    for (int32_t i = 0; i < loop_count; ++i) {
        if (height >= bottom && height <= top && scaled_size1 + offsetx >= offsety && offsetx <= item_height) {
            draw_line(buffer, pitch, std::max(offsetx, offsety), height, std::min(scaled_size1 + offsetx, item_height),
                      height, color);
        }

        if (offsetx >= offsety && offsetx <= item_height && scaled_size1 + height >= bottom && height <= top) {
            draw_line(buffer, pitch, offsetx, std::max(height, bottom), offsetx, std::min(scaled_size1 + height, top),
                      color);
        }

        offsetx += scaled_size2;

        if (height >= bottom && height <= top && offsetx >= offsety && offsetx - scaled_size1 <= item_height) {
            draw_line(buffer, pitch, std::max(offsetx - scaled_size1, offsety), height, std::min(offsetx, item_height),
                      height, color);
        }

        if (offsetx >= offsety && offsetx <= item_height && scaled_size1 + height >= bottom && height <= top) {
            draw_line(buffer, pitch, offsetx, std::max(height, bottom), offsetx, std::min(scaled_size1 + height, top),
                      color);
        }

        height += scaled_size2;

        if (height >= bottom && height <= top && offsetx >= offsety && offsetx - scaled_size1 <= item_height) {
            draw_line(buffer, pitch, std::max(offsetx - scaled_size1, offsety), height, std::min(offsetx, item_height),
                      height, color);
        }

        if (offsetx >= offsety && offsetx <= item_height && height >= bottom && height - scaled_size1 <= top) {
            draw_line(buffer, pitch, offsetx, std::min(height, top), offsetx, std::max(height - scaled_size1, bottom),
                      color);
        }

        offsetx -= scaled_size2;

        if (height >= bottom && height <= top && scaled_size1 + offsetx >= offsety && offsetx <= item_height) {
            draw_line(buffer, pitch, std::max(offsetx, offsety), height, std::min(scaled_size1 + offsetx, item_height),
                      height, color);
        }

        if (offsetx >= offsety && offsetx <= item_height && height >= bottom && height - scaled_size1 <= top) {
            draw_line(buffer, pitch, offsetx, std::min(height, top), offsetx, std::max(height - scaled_size1, bottom),
                      color);
        }

        height -= scaled_size2;
        scaled_size2 -= 2;
        ++offsetx;
        ++height;
        --scaled_size1;
        color ^= 0xFF;
    }
}

bool GameManager_RefreshOrders(uint16_t team, bool check_production) {
    CTInfo* team_info;
    bool is_player;

    team_info = &UnitsManager_TeamInfo[team];

    is_player = team_info->team_type == TEAM_TYPE_PLAYER;

    SDL_assert(team_info->team_type != TEAM_TYPE_REMOTE);

    const auto& complexes = team_info->team_units->GetComplexes();

    for (auto it = complexes.Begin(), it_end = complexes.End(); it != it_end; ++it) {
        Access_UpdateResourcesTotal(it->Get());

        if (!GameManager_OptimizeProduction(team, it->Get(), is_player, true) && !check_production) {
            return false;
        }

        if (ProductionManager_UpdateIndustryOrders(team, it->Get()) && is_player) {
            MessageManager_DrawMessage(Message(0xa9fd).AddIndex("complex", (*it).GetId()), MESSAGE_BOX_NOTICE,
                                       MESSAGE_BOX_MODELESS, false, true);
        }
    }

    Access_RenewAttackOrders(UnitsManager_MobileLandSeaUnits, team);
    Access_RenewAttackOrders(UnitsManager_MobileAirUnits, team);

    UnitsManager_TeamInfo[team].finished_turn = true;

    // Exit QuickBuild menu when player's turn ends
    if (team == GameManager_PlayerTeam && QuickBuild_MenuActive) {
        QuickBuild_MenuActive = false;
        GameManager_MenuUnitSelect(nullptr);
    }

    GameManager_ProcessTick(false);

    if (Remote_IsNetworkGame) {
        Remote_SendNetPacket_Signal(REMOTE_PACKET_06, team, 0);
    }

    GameManager_HandleTurnTimer();

    if (GameManager_PlayerTeam == team || !GameManager_PlayMode) {
        GameManager_GameState = GAME_STATE_9_END_TURN;

        GameManager_MenuClickEndTurnButton(false);
    }

    return true;
}

/* Limits the time of the others when a team has ended its turn. Nobody waits for computers that play alone.
 */
void GameManager_HandleTurnTimer() {
    if (GameManager_PlayMode != PLAY_MODE_TURN_BASED && !AiPlayer::IsDemoMode()) {
        int32_t timer_setting = ResourceManager_GetSettings()->GetNumericValue("endturn");
        bool flag = false;

        if (timer_setting < 15) {
            for (int32_t team = PLAYER_TEAM_RED; team < PLAYER_TEAM_MAX - 1; ++team) {
                if (UnitsManager_TeamInfo[team].team_type == TEAM_TYPE_COMPUTER &&
                    !UnitsManager_TeamInfo[team].finished_turn) {
                    timer_setting = 15;
                    flag = true;
                }
            }
        }

        if (timer_setting > 0 && !GameManager_RequestMenuExit) {
            if (GameManager_TurnTimerValue && !flag) {
                timer_setting = std::min(timer_setting, GameManager_TurnTimerValue);
            }

            GameManager_UpdateTurnTimer(true, timer_setting);
        }
    }
}

void GameManager_GetScaledMessageBoxBounds(Rect* bounds) {
    WindowInfo* window_message_box;

    window_message_box = WindowManager_GetWindow(WINDOW_MESSAGE_BOX);

    bounds->ulx = GameManager_MapWindowDrawBounds.ulx;
    bounds->uly = ((Gfx_MapScalingFactor * 10) / GFX_SCALE_DENOMINATOR) + GameManager_MapWindowDrawBounds.uly;
    bounds->lrx = (((window_message_box->window.lrx - window_message_box->window.ulx + 1) * Gfx_MapScalingFactor) /
                   GFX_SCALE_DENOMINATOR) +
                  bounds->ulx;
    bounds->lry = (((window_message_box->window.lry - window_message_box->window.uly + 1) * Gfx_MapScalingFactor) /
                   GFX_SCALE_DENOMINATOR) +
                  bounds->uly;
}

void GameManager_RenderScanRangeIndicators() {
    WindowInfo* window = WindowManager_GetWindow(WINDOW_MAIN_MAP);

    if (GameManager_SelectedUnit != nullptr) {
        if (GameManager_SelectedUnit->GetOrderState() == ORDER_STATE_EXECUTING_ORDER ||
            GameManager_SelectedUnit->GetOrderState() == ORDER_STATE_MOVE_GETTING_PATH ||
            GameManager_SelectedUnit->GetOrderState() == ORDER_STATE_READY_TO_EXECUTE_ORDER ||
            GameManager_SelectedUnit->GetOrder() == ORDER_BUILD) {
            if (GameManager_SelectedUnit->IsVisibleToTeam(GameManager_PlayerTeam)) {
                SmartPointer<UnitValues> unit_values(GameManager_SelectedUnit->GetBaseValues());
                UnitInfo* unit = &*GameManager_SelectedUnit;
                if (unit->team == GameManager_PlayerTeam && unit->path != nullptr) {
                    unit->path->Draw(unit, window);
                }
                if (GameManager_DisplayButtonRange) {
                    int32_t color;
                    if (Access_GetValidAttackTargetTypes(unit->GetUnitType()) & MOBILE_AIR_UNIT) {
                        color = COLOR_CHROME_YELLOW;
                    } else {
                        color = COLOR_RED;
                    }
                    GameManager_DrawCircle(unit, window, unit_values->GetAttribute(ATTRIB_RANGE), color);
                }
                if (GameManager_DisplayButtonScan) {
                    GameManager_DrawCircle(unit, window, unit_values->GetAttribute(ATTRIB_SCAN), COLOR_YELLOW);
                }
            }
        }
        if (GameManager_DisplayButtonLock && (GameManager_DisplayButtonRange || GameManager_DisplayButtonScan) &&
            GameManager_LockedUnits.GetCount()) {
            SmartPointer<UnitValues> unit_values;
            for (auto it = GameManager_LockedUnits.Begin(), it_end = GameManager_LockedUnits.End(); it != it_end;
                 ++it) {
                if ((*it).team != GameManager_PlayerTeam &&
                    ((*it).GetOrderState() == ORDER_STATE_EXECUTING_ORDER ||
                     (*it).GetOrderState() == ORDER_STATE_READY_TO_EXECUTE_ORDER)) {
                    if ((*it).IsVisibleToTeam(GameManager_PlayerTeam)) {
                        unit_values = (*it).GetBaseValues();
                        if (GameManager_DisplayButtonRange) {
                            int32_t color;
                            if (Access_GetValidAttackTargetTypes((*it).GetUnitType()) & MOBILE_AIR_UNIT) {
                                color = COLOR_CHROME_YELLOW;
                            } else {
                                color = COLOR_RED;
                            }
                            GameManager_DrawCircle(it->Get(), window, unit_values->GetAttribute(ATTRIB_RANGE), color);
                        }
                        if (GameManager_DisplayButtonScan) {
                            GameManager_DrawCircle(it->Get(), window, unit_values->GetAttribute(ATTRIB_SCAN),
                                                   COLOR_YELLOW);
                        }
                    }
                }
            }
        }
    }
}

void GameManager_RenderSiteZones() {
    WindowInfo* window = WindowManager_GetWindow(WINDOW_MAIN_MAP);
    const int32_t center_x = GameManager_SiteCell.x * GFX_MAP_TILE_SIZE + GFX_MAP_TILE_SIZE / 2;
    const int32_t center_y = GameManager_SiteCell.y * GFX_MAP_TILE_SIZE + GFX_MAP_TILE_SIZE / 2;

    GameManager_DrawRing(window, center_x, center_y, GameManager_SiteExclusionRadius, COLOR_RED);
    GameManager_DrawRing(window, center_x, center_y, GameManager_SiteProximityRadius, COLOR_YELLOW);
}

void GameManager_RenderSurveyIndicator(DrawMapBuffer* drawmap) {
    if (GameManager_DisplayButtonSurvey || GameManager_IsSurveyorSelected) {
        DrawMap_RenderSurveyDisplay(drawmap);
    }
}

void GameManager_RenderMultiSelectIndicator() {
    WindowInfo* window = WindowManager_GetWindow(WINDOW_MAIN_MAP);

    int32_t map_ulx{(GameManager_MultiSelectBounds.ulx * GFX_SCALE_DENOMINATOR) / Gfx_MapScalingFactor -
                    Gfx_MapWindowUlx};
    int32_t map_uly{(GameManager_MultiSelectBounds.uly * GFX_SCALE_DENOMINATOR) / Gfx_MapScalingFactor -
                    Gfx_MapWindowUly};
    int32_t map_lrx{(GameManager_MultiSelectBounds.lrx * GFX_SCALE_DENOMINATOR) / Gfx_MapScalingFactor -
                    Gfx_MapWindowUlx};
    int32_t map_lry{(GameManager_MultiSelectBounds.lry * GFX_SCALE_DENOMINATOR) / Gfx_MapScalingFactor -
                    Gfx_MapWindowUly};

    if (GameManager_MultiSelectBounds.ulx <= GameManager_MapWindowDrawBounds.lrx &&
        GameManager_MultiSelectBounds.lrx >= GameManager_MapWindowDrawBounds.ulx &&
        GameManager_MultiSelectBounds.uly <= GameManager_MapWindowDrawBounds.lry &&
        GameManager_MultiSelectBounds.lry >= GameManager_MapWindowDrawBounds.uly) {
        int32_t map_ulx2{std::max(map_ulx, 0)};
        int32_t map_uly2{std::max(map_uly, 0)};
        int32_t map_lrx2{std::min(map_lrx, WindowManager_MapWidth - 1)};
        int32_t map_lry2{std::min(map_lry, WindowManager_MapHeight - 1)};

        if (GameManager_MultiSelectBounds.uly >= GameManager_MapWindowDrawBounds.uly &&
            GameManager_MultiSelectBounds.uly <= GameManager_MapWindowDrawBounds.lry) {
            draw_line(window->buffer, window->width, map_ulx2, map_uly, map_lrx2, map_uly, COLOR_YELLOW);
        }
        if (GameManager_MultiSelectBounds.lrx >= GameManager_MapWindowDrawBounds.ulx &&
            GameManager_MultiSelectBounds.lrx <= GameManager_MapWindowDrawBounds.lrx) {
            draw_line(window->buffer, window->width, map_lrx, map_uly2, map_lrx, map_lry2, COLOR_YELLOW);
        }
        if (GameManager_MultiSelectBounds.lry >= GameManager_MapWindowDrawBounds.uly &&
            GameManager_MultiSelectBounds.lry <= GameManager_MapWindowDrawBounds.lry) {
            draw_line(window->buffer, window->width, map_ulx2, map_lry, map_lrx2, map_lry, COLOR_YELLOW);
        }
        if (GameManager_MultiSelectBounds.ulx >= GameManager_MapWindowDrawBounds.ulx &&
            GameManager_MultiSelectBounds.ulx <= GameManager_MapWindowDrawBounds.lrx) {
            draw_line(window->buffer, window->width, map_ulx, map_uly2, map_ulx, map_lry2, COLOR_YELLOW);
        }
    }
}

void GameManager_RenderMinimap() {
    if (GameManager_RenderMinimapDisplay) {
        WindowInfo* mmw = WindowManager_GetWindow(WINDOW_MINIMAP);
        const int32_t mmw_width{mmw->window.lrx - mmw->window.ulx + 1};
        const int32_t mmw_height{mmw->window.lry - mmw->window.uly + 1};
        Point map_size{ResourceManager_MapSize};
        const int32_t map_view_width{GameManager_MapView.lrx - GameManager_MapView.ulx + 1};
        const int32_t map_view_height{GameManager_MapView.lry - GameManager_MapView.uly + 1};

        buf_to_buf(ResourceManager_MinimapBgImage, mmw_width, mmw_height, mmw_width, mmw->buffer, mmw->width);

        if (map_size.x == ResourceManager_MinimapWindowSize.x && map_size.y == ResourceManager_MinimapWindowSize.y) {
            buf_to_buf(ResourceManager_MinimapUnits, map_size.x, map_size.y, map_size.x, mmw->buffer, mmw->width);

        } else {
            cscale(ResourceManager_MinimapUnits, map_size.x, map_size.y, map_size.x,
                   &mmw->buffer[ResourceManager_MinimapWindowOffset.y * mmw->width +
                                ResourceManager_MinimapWindowOffset.x],
                   mmw_width - ResourceManager_MinimapWindowOffset.x * 2,
                   mmw_height - ResourceManager_MinimapWindowOffset.y * 2, mmw->width);
        }

        draw_box(
            &mmw->buffer[ResourceManager_MinimapWindowOffset.y * mmw->width + ResourceManager_MinimapWindowOffset.x],
            mmw->width, GameManager_MapView.ulx * ResourceManager_MinimapWindowScale,
            GameManager_MapView.uly * ResourceManager_MinimapWindowScale,
            (static_cast<double>(GameManager_MapView.lrx) + 0.9) * ResourceManager_MinimapWindowScale,
            (static_cast<double>(GameManager_MapView.lry) + 0.9) * ResourceManager_MinimapWindowScale, COLOR_RED);

        if (GameManager_DisplayButtonMinimap2x) {
            uint8_t* minimap2x = new (std::nothrow) uint8_t[mmw_width * mmw_height];
            Point minimap_view_offset;

            minimap_view_offset.x = ResourceManager_MinimapWindowOffset.x / 2 +
                                    GameManager_GridCenterOffset.x * ResourceManager_MinimapWindowScale;
            minimap_view_offset.y = ResourceManager_MinimapWindowOffset.y / 2 +
                                    GameManager_GridCenterOffset.y * ResourceManager_MinimapWindowScale;

            uint8_t* address = &mmw->buffer[minimap_view_offset.y * mmw->width + minimap_view_offset.x];

            for (int32_t y = 0; y < (mmw_height / 2); ++y) {
                for (int32_t x = 0; x < (mmw_width / 2); ++x) {
                    minimap2x[(2 * y) * mmw_width + 2 * x] = address[y * mmw->width + x];
                    minimap2x[(2 * y) * mmw_width + 2 * x + 1] = address[y * mmw->width + x];
                }

                memcpy(&minimap2x[(2 * y + 1) * mmw_width], &minimap2x[(2 * y) * mmw_width], mmw_width);
            }

            buf_to_buf(minimap2x, mmw_width, mmw_height, mmw_width, mmw->buffer, mmw->width);

            delete[] minimap2x;
        }

        win_draw_rect(mmw->id, &mmw->window);
        GameManager_RenderMinimapDisplay = false;
    }
}

void GameManager_RenderMap() {
    bool is_message_box_active;

    if (ResourceManager_GetActiveWorld() == nullptr || GameManager_DisableMapRendering) {
        return;
    }

    if (GameManager_GridOffset.x || GameManager_GridOffset.y) {
        GameManager_UpdateMainMapView(MAP_VIEW_SCROLL, GameManager_GridOffset.x, GameManager_GridOffset.y);

        GameManager_GridOffset.x = 0;
        GameManager_GridOffset.y = 0;

    } else {
        GameManager_GridStepLevel = GameManager_QuickScroll;
        GameManager_GridStepOffset = 0;
    }

    DrawMap_RenderBuildMarker();

    if (GameManager_RenderFlag1) {
        if (GameManager_RenderMinimapDisplay) {
            if (GameManager_GameState == GAME_STATE_7_SITE_SELECT ||
                GameManager_GameState == GAME_STATE_12_DEPLOYING_UNITS ||
                GameManager_GameState == GAME_STATE_13_SITE_SELECTED) {
                GameManager_RenderMinimapDisplay = false;

            } else {
                memcpy(ResourceManager_MinimapUnits, ResourceManager_MinimapFov,
                       ResourceManager_MapSize.x * ResourceManager_MapSize.y);
            }
        }

        if (GameManager_RenderEnable) {
            Rect bounds = GameManager_MultiSelectBounds;
            WindowInfo* window = WindowManager_GetWindow(WINDOW_MAIN_MAP);
            int32_t width;
            int32_t height;

            width =
                (((GameManager_MousePosition2.x - window->window.ulx) * Gfx_MapScalingFactor) / GFX_SCALE_DENOMINATOR) +
                GameManager_MapWindowDrawBounds.ulx;
            height =
                (((GameManager_MousePosition2.y - window->window.uly) * Gfx_MapScalingFactor) / GFX_SCALE_DENOMINATOR) +
                GameManager_MapWindowDrawBounds.uly;

            GameManager_MultiSelectBounds.ulx =
                std::min(static_cast<int32_t>(GameManager_ScaledMousePosition.x), width);
            GameManager_MultiSelectBounds.uly =
                std::min(static_cast<int32_t>(GameManager_ScaledMousePosition.y), height);
            GameManager_MultiSelectBounds.lrx =
                std::max(static_cast<int32_t>(GameManager_ScaledMousePosition.x), width);
            GameManager_MultiSelectBounds.lry =
                std::max(static_cast<int32_t>(GameManager_ScaledMousePosition.y), height);

            bounds.ulx = std::min(bounds.ulx, GameManager_MultiSelectBounds.ulx);
            bounds.uly = std::min(bounds.uly, GameManager_MultiSelectBounds.uly);
            bounds.lrx = std::max(bounds.lrx, GameManager_MultiSelectBounds.lrx);
            bounds.lry = std::max(bounds.lry, GameManager_MultiSelectBounds.lry);

            GameManager_AddDrawBounds(&bounds);

            GameManager_RenderEnable = false;
        }

        is_message_box_active = MessageManager_MessageBox_IsActive;

        if (is_message_box_active) {
            Rect bounds;

            GameManager_GetScaledMessageBoxBounds(&bounds);
            if (DrawMap_IsInsideBounds(&bounds)) {
                GameManager_AddDrawBounds(&bounds);

            } else {
                is_message_box_active = false;
            }
        }

        DrawMapBuffer drawmap;

        DrawMap_RenderMapTiles(&drawmap, GameManager_DisplayButtonGrid);

        if (GameManager_HumanPlayerCount && GameManager_GameState == GAME_STATE_11_TURN_ACTIVE &&
            GameManager_ActiveTurnTeam != GameManager_PlayerTeam) {
            DrawMap_RedrawDirtyZones();

            GameManager_RenderMinimapDisplay = false;
            GameManager_RenderFlag1 = false;
            GameManager_RenderFlag2 = false;

        } else {
            const uint64_t current_time = timer_get();

            if (timer_elapsed_time(GameManager_MarkerColorUpdateTimestamp) >= TIMER_FPS_TO_MS(24) * 5) {
                GameManager_MarkerColor ^= 0xFF;
                GameManager_MarkerColorUpdateTimestamp = current_time;
            }

            DrawMap_RenderUnits();

            GameManager_RenderSurveyIndicator(&drawmap);

#if !defined(NDEBUG)
            TacticalOverlay_Render();
#endif /* !defined(NDEBUG) */

            GameManager_RenderScanRangeIndicators();
            GameManager_RenderSiteZones();

            if (is_message_box_active) {
                MessageManager_DrawMessageBox();
            }

            if (GameManager_RenderState == 2) {
                GameManager_RenderMultiSelectIndicator();
            }

            DrawMap_RedrawDirtyZones();

            GameManager_RenderFlag1 = false;
            GameManager_RenderFlag2 = false;

            GameManager_RenderMinimap();
        }
    }
}

bool GameManager_CargoSelection(uint16_t team) {
    CargoMenu cargo_menu(team);

    if (GameManager_HumanPlayerCount) {
        MessageManager_DrawMessage(Message(0xdf78).AddTeam("team", team), MESSAGE_BOX_INFO, MESSAGE_BOX_MODAL, true);
    }

    return cargo_menu.Run();
}

bool GameManager_PlayerMissionSetup(uint16_t team) {
    uint32_t team_gold;
    auto mission_supplies = &UnitsManager_TeamMissionSupplies[team];

    GameManager_GameState = GAME_STATE_7_SITE_SELECT;

    mouse_show();

    GameManager_PlayerTeam = team;
    GameManager_ActiveTurnTeam = team;

    ResourceManager_GetSettings()->SetNumericValue("player_clan", UnitsManager_TeamInfo[team].team_clan);

    if (GameManager_IsMapInitialized) {
        GameManager_UpdateMainMapView(MAP_VIEW_ZOOM, 4, 0, false);
        GameManager_ProcessTick(1);
    }

    mission_supplies->units.Clear();
    mission_supplies->cargos.Clear();

    do {
        GameManager_GameState = GAME_STATE_7_SITE_SELECT;

        auto clans = ResourceManager_GetClans();
        auto clan_id = ResourceManager_GetClanID(static_cast<TeamClanType>(UnitsManager_TeamInfo[team].team_clan));

        team_gold = ResourceManager_GetSettings()->GetNumericValue("start_gold");

        if (clans) {
            team_gold += clans->GetCredits(clan_id);
        }

        if (team_gold) {
            if (!GameManager_CargoSelection(team)) {
                return false;
            }

        } else {
            auto mission_manager = ResourceManager_GetMissionManager();

            if (mission_manager && mission_manager->GetGameRulesHandler()) {
                mission_supplies->team_gold = 0;
                UnitsManager_TeamInfo[team].stats_gold_spent_on_upgrades = 0;

                mission_supplies->units.Clear();
                mission_supplies->cargos.Clear();

                if (!mission_manager->GetGameRulesHandler()->GetMissionLoadout(team, clan_id, *mission_supplies)) {
                    return false;
                }
            }
        }

        if (!GameManager_IsMapInitialized) {
            GameManager_InitMap();
        }

        if (GameManager_HumanPlayerCount && !team_gold) {
            GameManager_DrawSelectSiteMessage(team);
        }

        UnitsManager_TeamMissionSupplies[team].proximity_alert_ack = 1;

        if (GameManager_SelectSite(team)) {
            MessageManager_MessageBox_IsActive = false;

            return true;
        }

    } while (GameManager_GameState != GAME_STATE_3_MAIN_MENU && GameManager_GameState != GAME_STATE_15_FATAL_ERROR &&
             team_gold);

    return false;
}

void GameManager_DrawSelectSiteMessage(uint16_t team) {
    MessageManager_DrawMessage(Message(0x851c).AddTeam("team", team), MESSAGE_BOX_INFO, MESSAGE_BOX_MODAL, true);
}

bool GameManager_SelectSite(uint16_t team) {
    int32_t proximity_alert_ack;
    bool flag;
    int32_t starting_position_x;
    int32_t starting_position_y;
    int32_t grid_x_overlap{0};
    int32_t grid_y_overlap{0};
    int32_t proximity_state;

    proximity_alert_ack = UnitsManager_TeamMissionSupplies[team].proximity_alert_ack;

    if (proximity_alert_ack == 1) {
        flag = true;

        MessageManager_DrawMessage(Message(0xdfe1), MESSAGE_BOX_INFO, MESSAGE_BOX_MODELESS);
        ResourceManager_GetSoundManager().PlayVoice(V_M278, V_F177);

    } else {
        flag = false;
    }

    while (proximity_alert_ack != 0 && proximity_alert_ack != 6) {
        MouseEvent::Clear();
        GameManager_GameState = GAME_STATE_7_SITE_SELECT;

        if (flag) {
            while (GameManager_GameState == GAME_STATE_7_SITE_SELECT) {
                GameManager_ProgressTurn();
            }
        }

        if (GameManager_GameState == GAME_STATE_14_EXIT_SITE_SELECT ||
            GameManager_GameState == GAME_STATE_3_MAIN_MENU || GameManager_GameState == GAME_STATE_15_FATAL_ERROR) {
            proximity_alert_ack = 6;
            break;
        }

        GameManager_GameState = GAME_STATE_7_SITE_SELECT;

        Cursor_SetCursor(CURSOR_HAND);

        starting_position_x = UnitsManager_TeamMissionSupplies[team].starting_position.x;
        starting_position_y = UnitsManager_TeamMissionSupplies[team].starting_position.y;

        if (flag && proximity_alert_ack == 2) {
            if (labs(starting_position_x - grid_x_overlap) <= 3 && labs(starting_position_y - grid_y_overlap) <= 3) {
                UnitsManager_TeamMissionSupplies[team].starting_position.x = grid_x_overlap;
                UnitsManager_TeamMissionSupplies[team].starting_position.y = grid_y_overlap;

                proximity_alert_ack = 4;

            } else {
                proximity_alert_ack = 1;
            }
        }

        if (proximity_alert_ack == 1 || proximity_alert_ack == 2 || proximity_alert_ack == 3) {
            GameManager_DrawProximityZones(starting_position_x, starting_position_y);
        }

        UnitsManager_TeamMissionSupplies[team].proximity_alert_ack = proximity_alert_ack;

        if (Remote_IsNetworkGame) {
            Remote_SendNetPacket_12(team);
            proximity_state = Remote_SiteSelectMenu();

        } else if (flag) {
            proximity_state = GameManager_UpdateProximityState(team);
        } else {
            proximity_state = proximity_alert_ack;
        }

        switch (proximity_state) {
            case 0:
            case 5:
            case 6: {
                flag = false;
                proximity_alert_ack = proximity_state;
            } break;

            case 2: {
                if (proximity_alert_ack == 4) {
                    flag = false;

                    if (!Remote_IsNetworkGame) {
                        proximity_alert_ack = 0;
                    }

                } else {
                    MessageManager_DrawMessage(Message(0x5cb4), MESSAGE_BOX_INFO, MESSAGE_BOX_MODELESS);

                    grid_x_overlap = starting_position_x;
                    grid_y_overlap = starting_position_y;

                    proximity_alert_ack = 2;
                    flag = true;
                }

            } break;

            case 3: {
                MessageManager_DrawMessage(Message(0x3a97), MESSAGE_BOX_WARNING, MESSAGE_BOX_MODELESS);

                proximity_alert_ack = 1;
                flag = true;
            } break;
        }
    }

    GameManager_SiteExclusionRadius = 0;
    GameManager_SiteProximityRadius = 0;
    GameManager_UpdateDrawBounds();

    return proximity_alert_ack == 0;
}

int32_t GameManager_UpdateProximityState(uint16_t team) {
    int32_t state;

    state = 0;

    for (int32_t i = PLAYER_TEAM_RED; i < PLAYER_TEAM_MAX - 1; ++i) {
        if (i != team && UnitsManager_TeamInfo[i].team_type == TEAM_TYPE_PLAYER) {
            switch (GameManager_CheckLandingZones(team, i)) {
                case 2: {
                    if (state == 0) {
                        state = 2;
                    }

                    if (UnitsManager_TeamMissionSupplies[i].proximity_alert_ack == 0 ||
                        UnitsManager_TeamMissionSupplies[i].proximity_alert_ack == 1) {
                        UnitsManager_TeamMissionSupplies[i].proximity_alert_ack = 2;
                    }

                } break;

                case 3: {
                    state = 3;
                    UnitsManager_TeamMissionSupplies[i].proximity_alert_ack = 3;

                } break;
            }
        }
    }

    return state;
}

int32_t GameManager_CheckLandingZones(uint16_t team1, uint16_t team2) {
    int32_t status;
    int32_t proximity_range;
    int32_t exclude_range;
    int32_t distance_x;
    int32_t distance_y;

    if (UnitsManager_TeamMissionSupplies[team2].units.GetCount()) {
        proximity_range = ResourceManager_GetSettings()->GetNumericValue("proximity_range");
        exclude_range = ResourceManager_GetSettings()->GetNumericValue("exclude_range");

        distance_x = labs(UnitsManager_TeamMissionSupplies[team1].starting_position.x -
                          UnitsManager_TeamMissionSupplies[team2].starting_position.x);

        distance_y = labs(UnitsManager_TeamMissionSupplies[team1].starting_position.y -
                          UnitsManager_TeamMissionSupplies[team2].starting_position.y);

        if (distance_x <= exclude_range && distance_y <= exclude_range) {
            status = 3;

        } else if (distance_x > proximity_range || distance_y > proximity_range ||
                   (UnitsManager_TeamMissionSupplies[team1].proximity_alert_ack == 4 &&
                    UnitsManager_TeamMissionSupplies[team2].proximity_alert_ack == 4)) {
            status = 0;

        } else {
            status = 2;
        }

    } else {
        status = 0;
    }

    return status;
}

void GameManager_InitMap() {
    mouse_hide();

    GameManager_LastZoomLevel = 0;
    Gfx_ZoomLevel = 0;

    GameManager_UpdateMainMapView(MAP_VIEW_ZOOM, 4, 0, false);
    GameManager_ProcessTick(1);
    mouse_show();

    GameManager_IsMapInitialized = true;
}

void GameManager_SelectNextUnit(int32_t seek_direction) {
    UnitInfo* unit;

    GameManager_ManagePlayerAction();
    GameManager_UpdateDrawBounds();

    unit = Access_SeekNextUnit(GameManager_PlayerTeam, &*GameManager_SelectedUnit, seek_direction);

    if (!unit) {
        unit = GameManager_GetFirstRelevantUnit(GameManager_PlayerTeam);
    }

    if (unit) {
        if (!GameManager_IsInsideMapView(unit)) {
            GameManager_UpdateMainMapView(MAP_VIEW_CENTER, unit->grid_x, unit->grid_y);
        }

        GameManager_MenuUnitSelect(unit);

    } else {
        GameManager_MenuUnitSelect(nullptr);
    }
}

/* the start pixel that puts the map's last pixel on the window's last screen pixel */
int32_t GameManager_GetMapViewStartLimit(int32_t map_pixels, int32_t window_pixels, int32_t view_pixels) {
    int32_t limit = std::max(0, map_pixels - view_pixels);

    while (Gfx_ScaleInt32(map_pixels - 1) - Gfx_ScaleInt32(limit) >= window_pixels) {
        ++limit;
    }

    return limit;
}

/* the last map pixel from start that is drawn inside the window */
int32_t GameManager_GetMapViewEnd(int32_t start, int32_t map_pixels, int32_t window_pixels, int32_t view_pixels) {
    int32_t end = std::min(start + view_pixels, map_pixels) - 1;

    while (Gfx_ScaleInt32(end) - Gfx_ScaleInt32(start) >= window_pixels) {
        --end;
    }

    return end;
}

bool GameManager_UpdateMapDrawBounds(int32_t ulx, int32_t uly) {
    const int32_t map_width = ResourceManager_MapSize.x * GFX_MAP_TILE_SIZE;
    const int32_t map_height = ResourceManager_MapSize.y * GFX_MAP_TILE_SIZE;
    int32_t width_pixels;
    int32_t height_pixels;
    int32_t lrx;
    int32_t lry;
    bool result;

    width_pixels = (WindowManager_MapWidth * Gfx_MapScalingFactor) / GFX_SCALE_DENOMINATOR;
    height_pixels = (WindowManager_MapHeight * Gfx_MapScalingFactor) / GFX_SCALE_DENOMINATOR;

    if (ulx < 0) {
        ulx = 0;
    }

    if (uly < 0) {
        uly = 0;
    }

    while (((width_pixels * GFX_SCALE_DENOMINATOR) / Gfx_MapScalingFactor) < WindowManager_MapWidth) {
        ++width_pixels;
    }

    while (((height_pixels * GFX_SCALE_DENOMINATOR) / Gfx_MapScalingFactor) < WindowManager_MapHeight) {
        ++height_pixels;
    }

    ulx = std::min(ulx, GameManager_GetMapViewStartLimit(map_width, WindowManager_MapWidth, width_pixels));
    uly = std::min(uly, GameManager_GetMapViewStartLimit(map_height, WindowManager_MapHeight, height_pixels));

    lrx = GameManager_GetMapViewEnd(ulx, map_width, WindowManager_MapWidth, width_pixels);
    lry = GameManager_GetMapViewEnd(uly, map_height, WindowManager_MapHeight, height_pixels);

    if (ulx == GameManager_MapWindowDrawBounds.ulx && uly == GameManager_MapWindowDrawBounds.uly &&
        lrx == GameManager_MapWindowDrawBounds.lrx && lry == GameManager_MapWindowDrawBounds.lry) {
        result = false;

    } else {
        GameManager_MapWindowDrawBounds.ulx = ulx;
        GameManager_MapWindowDrawBounds.uly = uly;
        GameManager_MapWindowDrawBounds.lrx = lrx;
        GameManager_MapWindowDrawBounds.lry = lry;

        Gfx_MapWindowUlx = (GameManager_MapWindowDrawBounds.ulx * GFX_SCALE_DENOMINATOR) / Gfx_MapScalingFactor;
        Gfx_MapWindowUly = (GameManager_MapWindowDrawBounds.uly * GFX_SCALE_DENOMINATOR) / Gfx_MapScalingFactor;

        GameManager_MapView.ulx = GameManager_MapWindowDrawBounds.ulx / GFX_MAP_TILE_SIZE;
        GameManager_MapView.uly = GameManager_MapWindowDrawBounds.uly / GFX_MAP_TILE_SIZE;
        GameManager_MapView.lrx = GameManager_MapWindowDrawBounds.lrx / GFX_MAP_TILE_SIZE;
        GameManager_MapView.lry = GameManager_MapWindowDrawBounds.lry / GFX_MAP_TILE_SIZE;

        result = true;
    }

    return result;
}

float GameManager_GetScrollRateLimit() { return GameManager_ScrollRateLimit; }

float GameManager_UpdateScrollRateLimit() {
    const uint64_t elapsed_time = timer_elapsed_time(GameManager_ScrollTimeStamp);
    const uint64_t time_limit = TIMER_FPS_TO_MS(Svga_GetScreenRefreshRate());

    GameManager_ScrollTimeStamp = timer_get();

    if (elapsed_time > time_limit * 1.5f) {
        GameManager_ScrollRateLimit = 1.5f;

    } else {
        GameManager_ScrollRateLimit = static_cast<float>(elapsed_time) / time_limit;
    }

    return GameManager_ScrollRateLimit;
}

bool GameManager_ScrollMainMapView(int32_t& offset_x, int32_t& offset_y) {
    bool result;
    GameManager_ScrollRate += GameManager_GridStepLevel * GameManager_GetScrollRateLimit();
    const int32_t step_level = GameManager_ScrollRate;

    offset_x = offset_x * step_level + GameManager_MapWindowDrawBounds.ulx;
    offset_y = offset_y * step_level + GameManager_MapWindowDrawBounds.uly;

    const auto last_map_view_ulx = GameManager_MapView.ulx;
    const auto last_map_view_uly = GameManager_MapView.uly;

    GameManager_ScrollRate -= step_level;
    GameManager_GridStepOffset += step_level;

    if (GameManager_UpdateMapDrawBounds(offset_x, offset_y)) {
        GameManager_MapViewCenter.x += GameManager_MapView.ulx - last_map_view_ulx;
        GameManager_MapViewCenter.y += GameManager_MapView.uly - last_map_view_uly;

        result = true;

    } else {
        result = false;
    }

    return result;
}

bool GameManager_CenterMainMapView(int32_t ulx, int32_t uly) {
    ulx = std::min(ResourceManager_MapSize.x - 4, std::max(ulx, (WindowManager_MapWidth / GFX_MAP_TILE_SIZE) / 2));
    uly = std::min(ResourceManager_MapSize.y - 4, std::max(uly, (WindowManager_MapHeight / GFX_MAP_TILE_SIZE) / 2));

    if (GameManager_MapViewCenter.x == ulx && GameManager_MapViewCenter.y == uly) {
        return false;
    }

    GameManager_MapViewCenter.x = ulx;
    GameManager_MapViewCenter.y = uly;

    ulx = (GameManager_MapViewCenter.x * GFX_MAP_TILE_SIZE) + GFX_MAP_TILE_SIZE / 2;
    uly = (GameManager_MapViewCenter.y * GFX_MAP_TILE_SIZE) + GFX_MAP_TILE_SIZE / 2;

    ulx -= (((WindowManager_MapWidth * Gfx_MapScalingFactor) / GFX_SCALE_DENOMINATOR) / 2);
    uly -= (((WindowManager_MapHeight * Gfx_MapScalingFactor) / GFX_SCALE_DENOMINATOR) / 2);

    return GameManager_UpdateMapDrawBounds(ulx, uly);
}

bool GameManager_ZoomMainMapView(int32_t zoom_level, bool mode) {
    zoom_level = std::min(64, std::max(ResourceManager_MainmapZoomLimit, zoom_level));

    if ((Gfx_ZoomLevel == static_cast<uint32_t>(zoom_level)) && !mode) {
        return false;
    }

    Gfx_ZoomLevel = zoom_level;
    Gfx_MapScalingFactor = GFX_SCALE_NUMERATOR / Gfx_ZoomLevel;

    GameManager_UpdateZoomSlider();

    GameManager_QuickScroll = ResourceManager_GetSettings()->GetNumericValue("quick_scroll");

    if (GameManager_QuickScroll < 4) {
        GameManager_QuickScroll = 16;
        ResourceManager_GetSettings()->SetNumericValue("quick_scroll", GameManager_QuickScroll);
    }

    GameManager_QuickScroll = (Gfx_MapScalingFactor * GameManager_QuickScroll) / GFX_SCALE_DENOMINATOR;

    GameManager_GridStepLevel = GameManager_QuickScroll;
    GameManager_GridStepOffset = 0;

    const Point last_center{GameManager_MapViewCenter};

    GameManager_MapViewCenter.x = 0;
    GameManager_MapViewCenter.y = 0;

    return GameManager_CenterMainMapView(last_center.x, last_center.y);
}

void GameManager_UpdateZoomSlider() {
    if (GameManager_GameState != GAME_STATE_7_SITE_SELECT) {
        WindowInfo* window{WindowManager_GetWindow(WINDOW_ZOOM_SLIDER_WINDOW)};
        const int32_t width = (25 + 3) * WindowManager_GetScale();
        const int32_t offset =
            ((window->window.lrx - window->window.ulx - width) * (64 - Gfx_ZoomLevel)) / 60 + width / 2;

        WindowManager_LoadSimpleImage(ZOOMPNL1, window->window.ulx, window->window.uly, false);
        WindowManager_LoadSimpleImage(ZOOMPTR, offset + window->window.ulx, window->window.uly + 1, true);

        win_draw_rect(window->id, &window->window);
    }
}

void GameManager_UpdateMainMapView(int32_t mode, int32_t ulx, int32_t uly, bool flag) {
    GameManager_UpdateScrollRateLimit();

    switch (mode) {
        case MAP_VIEW_ZOOM: {
            if (!GameManager_ZoomMainMapView(ulx, flag)) {
                return;
            }
        } break;

        case MAP_VIEW_CENTER: {
            if (!GameManager_CenterMainMapView(ulx, uly)) {
                return;
            }
        } break;

        case MAP_VIEW_SCROLL: {
            if (!GameManager_ScrollMainMapView(ulx, uly)) {
                return;
            }
        } break;
    }

    GameManager_UpdateGridCenterOffset(GameManager_DisplayButtonMinimap2x);
    GameManager_DeinitPopupButtons(false);
    GameManager_UpdateDrawBounds();

    if (GameManager_RenderState == 2) {
        GameManager_RenderEnable = true;
    }

    ResourceManager_GetSoundManager().UpdateSfxPosition();
}

/* With auto select, a unit of the player that can do nothing more this turn is done for the turn, and the next unit is
 * selected. Another team's unit only stays selected.
 */
void GameManager_AutoSelectNext(UnitInfo* unit) {
    if (!ResourceManager_GetSettings()->GetNumericValue("auto_select") || unit->team != GameManager_PlayerTeam ||
        GameManager_IsInteractable(unit)) {
        GameManager_EnableMainMenu(unit);

    } else {
        if (unit->GetOrder() == ORDER_AWAIT && !unit->IsDisabled()) {
            UnitsManager_SetNewOrder(unit, ORDER_REQUEST_COMMAND, ORDER_AWAIT, ORDER_STATE_READY_TO_EXECUTE_ORDER);
        }

        GameManager_SelectNextUnit(1);
        GameManager_EnableMainMenu(nullptr);
        GameManager_MenuClickFindButton();
    }
}

Point GameManager_GetStartPositionMiningStation(uint16_t team) {
    TeamMissionSupplies* supplies = &UnitsManager_TeamMissionSupplies[team];
    const int32_t max_resources = ResourceManager_GetSettings()->GetNumericValue("max_resources");
    const int32_t minimum_fuel = (max_resources * 8 + 10) / 20;
    const int32_t minimum_materials = (max_resources * 12 + 10) / 20;
    Point point(supplies->starting_position);
    int16_t cargo_raw{0};
    int16_t cargo_fuel{0};
    int16_t cargo_gold{0};

    Survey_GetTotalResourcesInArea(point.x, point.y, 1, &cargo_raw, &cargo_gold, &cargo_fuel, true, team);

    if (!GameManager_IsValidStartingPosition(point.x, point.y) || cargo_raw < minimum_materials ||
        cargo_fuel < minimum_fuel) {
        for (int32_t range = 1; range < 10; ++range) {
            point.x = supplies->starting_position.x - range;
            point.y = supplies->starting_position.y + range;

            for (int32_t direction = 0; direction < 8; direction += 2) {
                for (int32_t i = 0; i < 2 * range; ++i) {
                    point += DIRECTION_OFFSETS[direction];

                    if (GameManager_IsValidStartingPosition(point.x, point.y)) {
                        Survey_GetTotalResourcesInArea(point.x, point.y, 1, &cargo_raw, &cargo_gold, &cargo_fuel, true,
                                                       team);
                        if (cargo_raw >= minimum_materials && cargo_fuel >= minimum_fuel) {
                            return point;
                        }
                    }
                }
            }
        }
    }

    SDL_assert(GameManager_IsValidStartingPosition(point.x, point.y));

    return point;
}

Point GameManager_GetStartingPositionPowerGenerator(Point point, uint16_t team) {
    point.x -= 1;
    point.y += 2;

    for (int32_t direction = 0; direction < 8; direction += 2) {
        for (int32_t i = 0; i < 2; ++i) {
            point += DIRECTION_OFFSETS[direction];

            if (Access_IsAccessible(POWGEN, team, point.x, point.y, AccessModifier_SameClassBlocks)) {
                return point;
            }
        }

        point += DIRECTION_OFFSETS[direction];
    }

    point.y -= 1;

    return point;
}

void GameManager_GameSetup(int32_t game_state) {
    WindowInfo* window = WindowManager_GetWindow(WINDOW_MAIN_WINDOW);
    int32_t zoom_level;
    int32_t max_zoom_level;
    uint64_t timestamp;

    GameManager_InitUnitsAndGameState();

    if (Remote_IsNetworkGame) {
        if (game_state == GAME_STATE_6_GAME_SETUP) {
            Remote_SendNetPacket_Signal(REMOTE_PACKET_26, GameManager_PlayerTeam,
                                        UnitsManager_TeamInfo[GameManager_PlayerTeam].team_clan);
            ResourceManager_InitClanUnitValues(GameManager_PlayerTeam);
        }

        Randomizer_SetSeed(Remote_RngSeed);
    }

    Ai_Init();

    ResourceManager_GetPathsManager().Clear();

    if (game_state == GAME_STATE_6_GAME_SETUP) {
        const auto mission_category = ResourceManager_GetMissionManager()->GetMission()->GetCategory();

        GameManager_GameState = GAME_STATE_7_SITE_SELECT;

        if (!GameManager_InitGame()) {
            return;
        }

        MouseEvent::Clear();

        /* the intro's screen refresh runs no unit orders, so a game starts alike with or without it */
        GameManager_GameState = GAME_STATE_11_TURN_ACTIVE;

        if (mission_category == MISSION_CATEGORY_CUSTOM) {
            if (GameManager_PlayScenarioIntro) {
                Color* palette;

                GameManager_LandingSequence.DeleteButtons();
                palette = GameManager_MenuFadeOut(250);
                Movie_Play(DEMO1FLC);
                memcpy(WindowManager_ColorPalette, palette, PALETTE_STRIDE * PALETTE_SIZE);

                delete[] palette;

                WindowManager_LoadBigImage(FRAMEPIC, window, window->width, false, true, -1, -1, false, true);
                GameManager_ProcessTick(true);
                WindowManager_FadeIn(100);

                GameManager_PlayScenarioIntro = false;
            }
        }

        GameManager_LandingSequence.OpenPanel();

        zoom_level = 4;
        max_zoom_level = 64;

        if (ResourceManager_DisableEnhancedGraphics) {
            max_zoom_level = 32;
        }

        while (zoom_level <= max_zoom_level) {
            timestamp = timer_get();

            GameManager_UpdateMainMapView(MAP_VIEW_ZOOM, zoom_level, 0, false);
            GameManager_ProcessTick(false);
            process_bk();

            while ((timer_get() - timestamp) < TIMER_FPS_TO_MS(48)) {
                SDL_Delay(1);
            }

            zoom_level *= 2;
        }

    } else {
        const auto mission = ResourceManager_GetMissionManager()->GetMission();
        const auto mission_category = mission->GetCategory();
        const auto filepath = mission->GetMission();

        GameManager_GameState = GAME_STATE_10_LOAD_GAME;

        if (SaveLoad_Load(filepath, mission_category, !Remote_IsNetworkGame, Remote_IsNetworkGame)) {
            if (ResourceManager_GetMissionManager()->IsMissionStart()) {
                ResourceManager_GetMissionManager()->SetMissionStart(false);

                UnitsManager_RemoveCoveredConnectors();
                UnitsManager_RemoveDeadConnections();
                UnitsManager_RecountBuiltStatistics();
            }

            GameManager_UpdateDrawBounds();
            Access_UpdateVisibilityStatus(GameManager_AllVisible, false);

        } else {
            GameManager_GameState = GAME_STATE_3_MAIN_MENU;
            return;
        }

        GameManager_GameState = GAME_STATE_11_TURN_ACTIVE;

        GameManager_LandingSequence.OpenPanel();
        GameManager_UpdateHumanPlayerCount();
        GameManager_UpdateMainMapView(MAP_VIEW_ZOOM, 4, 0, false);

        // a team that has lost all its units looks at the middle of the map
        const auto unit = GameManager_GetFirstRelevantUnit(GameManager_PlayerTeam);
        const Point center = unit ? Point(unit->grid_x, unit->grid_y)
                                  : Point(ResourceManager_MapSize.x / 2, ResourceManager_MapSize.y / 2);

        GameManager_UpdateMainMapView(MAP_VIEW_CENTER, center.x, center.y);
        GameManager_ProcessTick(true);
    }

    GameManager_GameState = GAME_STATE_8_IN_GAME;

    Access_UpdateVisibilityStatus(GameManager_AllVisible, game_state == GAME_STATE_6_GAME_SETUP);

    ResourceManager_GetSoundManager().PlayMusic(
        static_cast<ResourceID>(ResourceManager_GetSettings()->GetNumericValue("world") / 6 + SNOW_MSC), true);

    GameManager_MenuAnimateDisplayControls();
    GameManager_MenuInitDisplayControls();
    GameManager_DisableMainMenu();
    GameManager_UpdateTurnTimer(false, GameManager_TurnTimerValue);
    GameManager_DrawMouseCoordinates(0, 0);

    mouse_hide();
    mouse_set_position(WindowManager_GetWidth(window) / 2, WindowManager_GetHeight(window) / 2);
    mouse_show();

    GameManager_LogGameStart();
    Frame_RestartTicks();
}

/* Marks a new or loaded game in the AI log, starts its order log game and its frame figures.
 */
void GameManager_LogGameStart() {
#if !defined(NDEBUG)
    if (const World* world = ResourceManager_GetActiveWorld()) {
        AILOG(log, "Game start on world {}, {}x{} map.", ResourceManager_GetResourceID(world->GetResourceId()),
              world->GetMapSize().x, world->GetMapSize().y);
    }
#endif /* !defined(NDEBUG) */

    ORDER_LOG_GAME_START();
    Frame_StartGame();
}

void GameManager_GameLoopCleanup() {
    ORDER_LOG_GAME_END();

    Remote_UpdatePauseTimer = false;
    GameManager_RequestMenuExit = false;
    GameManager_TurnTimerValue = 0;

    ResourceManager_GetSoundManager().FreeAllSamples();

    GameManager_DeinitPopupButtons(false);

    if (Remote_IsNetworkGame) {
        Remote_LeaveGame(GameManager_PlayerTeam, true);
    }

    GameManager_SelectedUnit = nullptr;

    GameManager_LandingSequence.ClosePanel();

    for (int32_t team = PLAYER_TEAM_RED; team < PLAYER_TEAM_MAX; ++team) {
        UnitsManager_TeamInfo[team].heat_map.reset();
    }

    UnitsManager_GroundCoverUnits.Clear();
    UnitsManager_MobileLandSeaUnits.Clear();
    UnitsManager_ParticleUnits.Clear();
    UnitsManager_StationaryUnits.Clear();
    UnitsManager_MobileAirUnits.Clear();

    Hash_UnitHash.Clear();
    Hash_MapHash.Clear();

    GameManager_SelectedUnit = nullptr;
    GameManager_TempTape = nullptr;

    ResourceManager_CargoMap = nullptr;

    delete GameManager_TurnTimerImageNormal;
    GameManager_TurnTimerImageNormal = nullptr;

    delete GameManager_TurnTimerImageScaled;
    GameManager_TurnTimerImageScaled = nullptr;

    GameManager_MenuDeinitDisplayControls();
    ResourceManager_FreeResources();
}

void GameManager_UpdateProductions(uint16_t team, SmartList<UnitInfo>* units) {
    for (auto it = units->Begin(), it_end = units->End(); it != it_end; ++it) {
        if ((*it).team == team) {
            (*it).UpdateProduction();
        }
    }
}

void GameManager_ResupplyUnits(uint16_t team, SmartList<UnitInfo>* units) {
    for (auto it = units->Begin(), it_end = units->End(); it != it_end; ++it) {
        if ((*it).team == team && !(*it).IsDisabled()) {
            (*it).Resupply();
        }
    }
}

/* a change of what the team produces or consumes is decided but not carried out yet */
bool GameManager_IsEconomyOrderPending(uint16_t team) {
    SmartList<UnitInfo>* const unit_lists[] = {&UnitsManager_StationaryUnits, &UnitsManager_MobileLandSeaUnits};
    bool result = false;

    for (uint32_t i = 0; i < std::size(unit_lists) && !result; ++i) {
        for (auto it = unit_lists[i]->Begin(), it_end = unit_lists[i]->End(); it != it_end && !result; ++it) {
            if ((*it).team == team) {
                const UnitOrderType order = (*it).GetOrder();
                const UnitOrderStateType state = (*it).GetOrderState();

                if (order == ORDER_BUILD) {
                    result = state == ORDER_STATE_INIT || state == ORDER_STATE_IN_PROGRESS ||
                             state == ORDER_STATE_IN_TRANSITION || state == ORDER_STATE_BUILD_CANCEL ||
                             state == ORDER_STATE_BUILD_ABORT;

                } else if (order == ORDER_POWER_ON || order == ORDER_POWER_OFF) {
                    result = state == ORDER_STATE_INIT;
                }
            }
        }
    }

    return result;
}

void GameManager_ManageEconomy(uint16_t team) {
    SDL_assert(!GameManager_IsEconomyOrderPending(team));

    UnitsManager_TeamInfo[team].team_units->OptimizeComplexes(team);

    UnitsManager_ProcessEconomyOrders(team);

    const auto& complexes = UnitsManager_TeamInfo[team].team_units->GetComplexes();

    for (auto it = complexes.Begin(), it_end = complexes.End(); it != it_end; ++it) {
        Access_UpdateResourcesTotal(it->Get());
    }

    SDL_assert(!GameManager_IsEconomyOrderPending(team));

    GameManager_UpdateProductions(team, &UnitsManager_MobileLandSeaUnits);
    GameManager_UpdateProductions(team, &UnitsManager_StationaryUnits);
    GameManager_UpdateProductions(team, &UnitsManager_MobileAirUnits);

    GameManager_ResupplyUnits(team, &UnitsManager_MobileLandSeaUnits);
    GameManager_ResupplyUnits(team, &UnitsManager_StationaryUnits);
    GameManager_ResupplyUnits(team, &UnitsManager_MobileAirUnits);

    for (int32_t i = 0; i < RESEARCH_TOPIC_COUNT; ++i) {
        ResearchTopic* topic = &UnitsManager_TeamInfo[team].research_topics[i];

        if (topic->allocation && topic->turns_to_complete == 0) {
            ResearchMenu_UpdateResearchProgress(team, i, 0);
        }
    }
}

void GameManager_UpdateScoreGraph() {
    for (int32_t team = PLAYER_TEAM_RED; team < PLAYER_TEAM_MAX - 1; ++team) {
        memmove(&UnitsManager_TeamInfo[team].score_graph[0], &UnitsManager_TeamInfo[team].score_graph[1],
                sizeof(UnitsManager_TeamInfo[team].score_graph) - sizeof(int16_t));

        UnitsManager_TeamInfo[team]
            .score_graph[(sizeof(UnitsManager_TeamInfo[team].score_graph) - sizeof(int16_t)) / sizeof(int16_t)] =
            UnitsManager_TeamInfo[team].team_points;
    }
}

uint16_t GameManager_EvaluateWinner() {
    uint16_t result;

    if (ini_setting_victory_type == VICTORY_TYPE_SCORE) {
        uint16_t highest_team_points_team = 0;
        int64_t highest_team_points = -1;

        for (uint16_t i = 0; i < PLAYER_TEAM_MAX - 1; ++i) {
            if (UnitsManager_TeamInfo[i].team_type != TEAM_TYPE_NONE &&
                UnitsManager_TeamInfo[i].team_type != TEAM_TYPE_ELIMINATED &&
                UnitsManager_TeamInfo[i].team_points > highest_team_points) {
                highest_team_points = UnitsManager_TeamInfo[i].team_points;
                highest_team_points_team = i;
            }
        }

        result = highest_team_points_team;

    } else {
        result = 0;
    }

    return result;
}

void GameManager_AnnounceWinner(uint16_t team) {
    uint16_t winner;

    winner = GameManager_EvaluateWinner();

    if (winner != team) {
        ResourceID resource_id1;
        ResourceID resource_id2;
        int32_t sample_count;

        sample_count = 1;

        resource_id1 = static_cast<ResourceID>(V_M118 + winner * (sample_count + 1));
        resource_id2 = static_cast<ResourceID>(resource_id1 + sample_count);

        ResourceManager_GetSoundManager().PlayVoice(resource_id1, resource_id2);
    }
}

void GameManager_DrawTurnCounter(int32_t turn_count) {
    GameManager_DrawDisplayPanel(MENU_DISPLAY_CONTROL_TURN_COUNTER, std::to_string(turn_count).c_str(), 0xA2);
}

void GameManager_DrawTimer(const char* text, int32_t color) {
    Rect bounds;
    WindowInfo window;
    Image* turn_timer_image;

    window.id = win_get_top_win(WindowManager_WindowWidth / 2, WindowManager_WindowHeight / 2);
    window.buffer = win_get_buf(window.id);
    window.window.ulx = 0;
    window.window.uly = 0;
    window.window.lrx = win_width(window.id) - 1;
    window.window.lry = win_height(window.id) - 1;
    window.width = win_width(window.id);

    if (window.width == 640) {
        bounds.ulx = 524;
        bounds.uly = 10;
        bounds.lrx = bounds.ulx + 62;
        bounds.lry = bounds.uly + 24;

        if (!GameManager_TurnTimerImageNormal) {
            GameManager_TurnTimerImageNormal =
                new (std::nothrow) Image(bounds.ulx, bounds.uly, bounds.lrx - bounds.ulx, bounds.lry - bounds.uly);
            GameManager_TurnTimerImageNormal->Copy(&window);
        }

        turn_timer_image = GameManager_TurnTimerImageNormal;

    } else {
        bounds.ulx = WindowManager_ScaleUlx(&window, 524);
        bounds.uly = WindowManager_ScaleUly(&window, 10);
        bounds.lrx = bounds.ulx + 62;
        bounds.lry = bounds.uly + 24;

        if (!GameManager_TurnTimerImageScaled) {
            GameManager_TurnTimerImageScaled =
                new (std::nothrow) Image(bounds.ulx, bounds.uly, bounds.lrx - bounds.ulx, bounds.lry - bounds.uly);
            GameManager_TurnTimerImageScaled->Copy(&window);
        }

        turn_timer_image = GameManager_TurnTimerImageScaled;
    }

    turn_timer_image->Write(&window);

    Text_SetFont(GNW_TEXT_FONT_5);

    Text_TextBox(window.buffer, window.width, text, bounds.ulx, bounds.uly, bounds.lrx - bounds.ulx,
                 bounds.lry - bounds.uly, color, true);

    win_draw_rect(window.id, &bounds);
}

void GameManager_DrawTurnTimer(int32_t turn_time, bool mode) {
    const std::string text = std::format("{:02}:{:02}", turn_time / 60, turn_time % 60);
    int32_t color;

    if (turn_time <= 20) {
        if (GameManager_IsTurnTimerActive && GameManager_PlayerTeam == GameManager_ActiveTurnTeam) {
            if (turn_time == 20 && ResourceManager_GetSettings()->GetNumericValue("timer") > 20) {
                ResourceManager_GetSoundManager().PlayVoice(V_M272, V_F273);
            } else if (!UnitsManager_TeamInfo[GameManager_PlayerTeam].finished_turn &&
                       ResourceManager_GetSettings()->GetNumericValue("timer") > 20 && Remote_UpdatePauseTimer) {
                ResourceManager_GetSoundManager().PlayVoice(V_M275, V_F275);
            }

            GameManager_IsTurnTimerActive = false;
        }

        color = COLOR_RED;

    } else {
        color = 0xA2;
    }

    if (mode) {
        GameManager_DrawTimer(text.c_str(), color);

    } else {
        GameManager_DrawDisplayPanel(MENU_DISPLAY_CONTROL_TURN_TIMER, text.c_str(), color);
    }
}

void GameManager_UpdateTurnTimer(bool mode, int32_t turn_time) {
    GameManager_TurnTimerValue = turn_time;
    if (GameManager_TurnTimerValue) {
        Remote_UpdatePauseTimer = mode;

        if (Remote_UpdatePauseTimer) {
            Remote_PauseTimeStamp = timer_get();
            GameManager_TurnTimerTicks = 0;
        }
    } else {
        Remote_UpdatePauseTimer = false;
    }

    GameManager_DrawTurnTimer(GameManager_TurnTimerValue);
    GameManager_RequestMenuExit = false;
}

void GameManager_DrawDisplayPanel(int32_t control_id, const char* text, int32_t color, int32_t ulx) {
    if (GameManager_DisplayControlsInitialized) {
        struct MenuDisplayControl* control = &GameManager_MenuDisplayControls[control_id];
        struct ImageSimpleHeader* image =
            reinterpret_cast<struct ImageSimpleHeader*>(ResourceManager_LoadResource(control->resource_id));

        buf_to_buf(&image->transparent_color, image->width, image->height, image->width, control->image->GetData(),
                   image->width);

        Text_SetFont(GNW_TEXT_FONT_5);

        Text_TextBox(control->image->GetData(), image->width, text, ulx, 0, image->width - ulx, image->height, color,
                     true);

        control->button->CopyUp(control->image->GetData());

        control->button->Disable();
        control->button->Enable();
    }
}

/* Shows the name of a unit in the panel for the unit under the cursor, or nothing if there is none.
 */
void GameManager_DrawUnitDescription(UnitInfo* unit) {
    std::string text;

    if (unit) {
        text = unit->GetDisplayName();
    }

    GameManager_DrawDisplayPanel(MENU_DISPLAY_CONTROL_UNIT_DESCRIPTION, text.c_str(), 0xA2);
}

void GameManager_UpdateGuiControl(uint16_t team) {
    WindowInfo* window;

    GameManager_UpdateTurnTimer(false, 0);
    GameManager_MenuClickSurveyButton(false);
    GameManager_MenuClickStatusButton(false);
    GameManager_MenuClickColorsButton(false);
    GameManager_MenuClickHitsButton(false);
    GameManager_MenuClickAmmoButton(false);
    GameManager_MenuClickRangeButton(false);
    GameManager_MenuClickScanButton(false);
    GameManager_MenuClickGridButton(false);
    GameManager_MenuClickMinimap2xButton(false);
    GameManager_MenuClickMinimapTntButton(false);
    GameManager_MenuDeleteFlic();
    GameManager_FillOrRestoreWindow(WINDOW_CORNER_FLIC, COLOR_BLACK, true);
    GameManager_FillOrRestoreWindow(WINDOW_STAT_WINDOW, COLOR_BLACK, true);

    if (GameManager_SelectedUnit != nullptr) {
        ResourceManager_GetSoundManager().PlaySfx(&*GameManager_SelectedUnit, Unit::SFX_TYPE_INVALID);
    }

    GameManager_UpdateMainMapView(MAP_VIEW_ZOOM, 4, 0);
    GameManager_ProcessTick(true);
    Access_UpdateMinimapFogOfWar(team, false, true);

    window = WindowManager_GetWindow(WINDOW_MINIMAP);

    const int32_t window_width{window->window.lrx - window->window.ulx + 1};
    const int32_t window_height{window->window.lry - window->window.uly + 1};

    if (ResourceManager_MapSize.x == window_width && ResourceManager_MapSize.y == window_height) {
        buf_to_buf(ResourceManager_MinimapFov, ResourceManager_MapSize.x, ResourceManager_MapSize.y,
                   ResourceManager_MapSize.x, window->buffer, window->width);

    } else {
        cscale(ResourceManager_MinimapFov, ResourceManager_MapSize.x, ResourceManager_MapSize.y,
               ResourceManager_MapSize.x, window->buffer, window_width, window_height, window->width);
    }

    win_draw_rect(window->id, &window->window);

    MessageManager_DrawMessage(Message(0xc2eb).AddTeam("team", team), MESSAGE_BOX_INFO, MESSAGE_BOX_MODAL, true);

    GameManager_PlayerTeam = team;

    GameManager_UpdatePanelButtons(team);
}

uint16_t GameManager_GetCrc16(uint16_t data, uint16_t crc_checksum) {
    for (int32_t i = 0; i < 16; ++i) {
        if (crc_checksum & 0x8000) {
            crc_checksum = (crc_checksum << 1) ^ 0x1021u;
        } else {
            crc_checksum <<= 1;
        }
    }

    return crc_checksum ^ data;
}

uint16_t GameManager_GetUnitListChecksum(SmartList<UnitInfo>* units, uint16_t team, uint16_t crc_checksum) {
    if (UnitsManager_TeamInfo[team].team_type != TEAM_TYPE_NONE || team == PLAYER_TEAM_ALIEN) {
        for (auto it = units->Begin(), it_end = units->End(); it != it_end; ++it) {
            if ((*it).GetId() != UnitInfo::NO_ID && !((*it).flags & EXPLODING) && (*it).team == team) {
                crc_checksum = GameManager_GetCrc16((*it).team, crc_checksum);
                crc_checksum = GameManager_GetCrc16((*it).GetUnitType(), crc_checksum);
                crc_checksum = GameManager_GetCrc16((*it).unit_id, crc_checksum);
                crc_checksum = GameManager_GetCrc16((*it).grid_x, crc_checksum);
                crc_checksum = GameManager_GetCrc16((*it).grid_y, crc_checksum);
                crc_checksum = GameManager_GetCrc16((*it).hits, crc_checksum);

                if (!((*it).flags & STATIONARY)) {
                    crc_checksum = GameManager_GetCrc16((*it).speed, crc_checksum);
                }

                crc_checksum = GameManager_GetCrc16((*it).shots, crc_checksum);

                if (ResourceManager_GetUnit((*it).GetUnitType()).GetCargoType()) {
                    crc_checksum = GameManager_GetCrc16((*it).storage, crc_checksum);
                }

                crc_checksum = GameManager_GetCrc16((*it).ammo, crc_checksum);
            }
        }
    }

    return crc_checksum;
}

uint16_t GameManager_GetUnitsChecksum() {
    uint16_t crc_checksum = 0xFFFF;

    for (int32_t team = PLAYER_TEAM_RED; team < PLAYER_TEAM_MAX; ++team) {
        crc_checksum = GameManager_GetUnitListChecksum(&UnitsManager_GroundCoverUnits, team, crc_checksum);
    }

    for (int32_t team = PLAYER_TEAM_RED; team < PLAYER_TEAM_MAX; ++team) {
        crc_checksum = GameManager_GetUnitListChecksum(&UnitsManager_MobileLandSeaUnits, team, crc_checksum);
    }

    for (int32_t team = PLAYER_TEAM_RED; team < PLAYER_TEAM_MAX; ++team) {
        crc_checksum = GameManager_GetUnitListChecksum(&UnitsManager_StationaryUnits, team, crc_checksum);
    }

    for (int32_t team = PLAYER_TEAM_RED; team < PLAYER_TEAM_MAX; ++team) {
        crc_checksum = GameManager_GetUnitListChecksum(&UnitsManager_MobileAirUnits, team, crc_checksum);
    }

    return crc_checksum;
}

bool GameManager_CheckDesync() {
    bool result;

    if (Remote_IsNetworkGame) {
        if (Remote_CheckDesync(GameManager_PlayerTeam, GameManager_GetUnitsChecksum())) {
            result = true;

        } else {
            if (!GameManager_AutoSaveWritten) {
                /* without an auto-save of its own the game has nothing to restart from */
                GameManager_GameState = GAME_STATE_3_MAIN_MENU;

                MessageManager_DrawMessage(Message(0xdf36), MESSAGE_BOX_INFO, MESSAGE_BOX_MODAL);

            } else if (DesyncMenu_Menu()) {
                const auto mission = ResourceManager_GetMissionManager()->GetMission();
                const auto save_file_category = SaveLoad_GetSaveFileCategory(mission->GetCategory());

                /* the restart loads the auto-save, not the file the game was started or loaded from */
                if (!SaveLoad_LoadSlotMission(save_file_category, 10) ||
                    !GameManager_LoadGame(10, GameManager_MenuFadeOut())) {
                    GameManager_GameState = GAME_STATE_3_MAIN_MENU;

                    MessageManager_DrawMessage(Message(0xdf36), MESSAGE_BOX_INFO, MESSAGE_BOX_MODAL);
                }

            } else {
                GameManager_GameState = GAME_STATE_3_MAIN_MENU;
            }

            MouseEvent::Clear();

            result = false;
        }

    } else {
        result = true;
    }

    return result;
}

void GameManager_UpdateGui(uint16_t team, int32_t game_state, bool enable_autosave) {
    int32_t ini_timer_setting;
    const auto mission_category = ResourceManager_GetMissionManager()->GetMission()->GetCategory();

    GameManager_ActiveTurnTeam = team;

    GameManager_EnableMainMenu(nullptr);

    if (game_state == GAME_STATE_10_LOAD_GAME) {
        ini_timer_setting = ResourceManager_GetSettings()->GetNumericValue("timer");
        GameManager_GameState = SaveLoadMenu_GameState;

        GameManager_UpdatePanelButtons(GameManager_PlayerTeam);

    } else {
        ini_timer_setting = ResourceManager_GetSettings()->GetNumericValue("timer");
        GameManager_GameState = GAME_STATE_11_TURN_ACTIVE;
    }

    switch (UnitsManager_TeamInfo[team].team_type) {
        case TEAM_TYPE_ELIMINATED:
        case TEAM_TYPE_NONE: {
            GameManager_GameState = GAME_STATE_9_END_TURN;
            return;
        } break;

        case TEAM_TYPE_PLAYER: {
            GameManager_MenuClickEndTurnButton(true);

            if (GameManager_PlayerTeam != team) {
                if (GameManager_HumanPlayerCount) {
                    GameManager_UpdateGuiControl(team);
                }

                GameManager_PlayerTeam = team;

                Access_UpdateMinimapFogOfWar(team, GameManager_AllVisible);
            }

            if (game_state != GAME_STATE_10_LOAD_GAME) {
                if (ini_setting_victory_type == VICTORY_TYPE_DURATION &&
                    GameManager_TurnCounter == (ini_setting_victory_limit - 9)) {
                    DialogMenu_Menu(_(4556));
                }

                GameManager_ProgressBuildState(team);

                if (GameManager_SelectedUnit != nullptr) {
                    GameManager_UpdateInfoDisplay(&*GameManager_SelectedUnit);

                } else if (GameManager_TurnCounter == 1) {
                    GameManager_SelectNextUnit(1);
                }
            }
        } break;

        case TEAM_TYPE_COMPUTER: {
            if (game_state != GAME_STATE_10_LOAD_GAME) {
                GameManager_ProgressBuildState(team);

                ini_timer_setting = ResourceManager_GetSettings()->GetNumericValue("endturn");

                if (ini_timer_setting < 45) {
                    ini_timer_setting = 45;
                }
            }

            Ai_BeginTurn(team);

            GameManager_MenuClickEndTurnButton(0);
        } break;

        case TEAM_TYPE_REMOTE: {
            if (game_state != GAME_STATE_10_LOAD_GAME) {
                GameManager_ProgressBuildState(team);
            }
        } break;
    }

    GameManager_IsTurnTimerActive = true;

    if (AiPlayer::IsDemoMode()) {
        // only a turn that goes round in circles runs out of time
        ini_timer_setting = GameManager_DemoTurnTime;
    }

    GameManager_UpdateTurnTimer(true, ini_timer_setting);

    if (game_state == GAME_STATE_10_LOAD_GAME && mission_category == MISSION_CATEGORY_TRAINING &&
        GameManager_SelectedUnit != nullptr) {
        GameManager_DrawUnitStatusMessage(&*GameManager_SelectedUnit);
    }

    if (GameManager_CheckDesync()) {
        if (enable_autosave && mission_category != MISSION_CATEGORY_DEMO &&
            ResourceManager_GetSettings()->GetNumericValue("auto_save")) {
            const auto file_name = SaveLoad_GetSaveFileName(SaveLoad_GetSaveFileCategory(mission_category), 10);

            SaveLoadMenu_Save(file_name, "", false, true);

            GameManager_AutoSaveWritten = true;
        }

        if (GameManager_ActiveTurnTeam == GameManager_PlayerTeam) {
            ResourceManager_GetSoundManager().PlayVoice(V_M053, V_F053);
        }
    }

    while (GameManager_GameState == GAME_STATE_8_IN_GAME) {
        GameManager_ProgressTurn();
    }
}

bool GameManager_AreTeamsFinishedTurn() {
    for (int32_t team = PLAYER_TEAM_RED; team < PLAYER_TEAM_MAX - 1; ++team) {
        if (UnitsManager_TeamInfo[team].team_type != TEAM_TYPE_NONE &&
            UnitsManager_TeamInfo[team].team_type != TEAM_TYPE_ELIMINATED &&
            !UnitsManager_TeamInfo[team].finished_turn) {
            return false;
        }
    }

    return true;
}

bool GameManager_IsInsideMapView(UnitInfo* unit) {
    bool result;

    if (unit->flags & BUILDING) {
        if (unit->grid_x <= GameManager_MapView.lrx && unit->grid_y <= GameManager_MapView.lry &&
            unit->grid_x + 1 >= GameManager_MapView.ulx && unit->grid_y + 1 >= GameManager_MapView.uly) {
            result = true;

        } else {
            result = false;
        }

    } else if (unit->grid_x <= GameManager_MapView.lrx && unit->grid_y <= GameManager_MapView.lry &&
               unit->grid_x >= GameManager_MapView.ulx && unit->grid_y >= GameManager_MapView.uly) {
        result = true;

    } else {
        result = false;
    }

    return result;
}

bool GameManager_OptimizeProduction(uint16_t team, Complex* complex, bool is_player_team, bool mode) {
    bool result;

    if (complex->material >= 0 && complex->fuel >= 0 && complex->gold >= 0 && complex->power >= 0 &&
        complex->workers >= 0) {
        result = true;

    } else {
        if (UnitsManager_TeamInfo[team].team_type != TEAM_TYPE_PLAYER) {
            is_player_team = false;
        }

        if (mode) {
            if (GameManager_SelectedUnit != nullptr && UnitsManager_TeamInfo[team].team_type == TEAM_TYPE_PLAYER &&
                GameManager_SelectedUnit->GetComplex() == complex) {
                ProductionManager_OptimizeProduction(team, complex, &*GameManager_SelectedUnit, is_player_team);

            } else {
                ProductionManager_OptimizeProduction(team, complex, nullptr, is_player_team);
            }

            result = false;

        } else {
            result = false;
        }
    }

    return result;
}

void GameManager_ProgressTurn() {
    do {
        GameManager_Progress2 = true;
        GameManager_ProcessInput();
    } while (GameManager_Progress1 && GameManager_Progress2);

    GameManager_ProcessTick(false);
}

void GameManager_ResetRenderState() {
    if (GameManager_RenderState) {
        GameManager_UpdateDrawBounds();
    }

    GameManager_RenderState = 0;
    GameManager_RenderEnable = false;
    GameManager_DeinitPopupButtons(false);
    GameManager_ManagePlayerAction();
    MessageManager_ClearMessageBox();
}

bool GameManager_ProcessPopupMenuInput(int32_t key) {
    // the keys of the popup work where the popup opens
    if (key > 255 || key < 0 || GameManager_SelectedUnit == nullptr ||
        UnitsManager_TeamInfo[GameManager_SelectedUnit->team].team_type != TEAM_TYPE_PLAYER ||
        !GameManager_IsPopupAdmitted(&*GameManager_SelectedUnit) || GameManager_GameState == GAME_STATE_7_SITE_SELECT ||
        QuickBuild_MenuActive) {
        return false;
    }

    {
        bool flag;
        bool result;

        flag = false;

        if (GameManager_PopupButtons.popup_count == 0) {
            flag = true;

            UnitsManager_InitPopup(&*GameManager_SelectedUnit, &GameManager_PopupButtons);
        }

        if (GameManager_PopupButtons.popup_count) {
            int32_t button_index;

            key = input_key_to_upper(key);

            for (button_index = 0; button_index < GameManager_PopupButtons.popup_count; ++button_index) {
                if (input_key_to_upper(GameManager_PopupButtons.position[button_index]) == key) {
                    break;
                }

                if (input_key_to_upper(GameManager_PopupButtons.caption[button_index][0]) == key) {
                    break;
                }
            }

            result = button_index < GameManager_PopupButtons.popup_count;

            if (flag) {
                GameManager_PopupButtons.popup_count = 0;
            }

            if (result) {
                ResourceManager_GetSoundManager().PlaySfx(KCARG0);
                GameManager_PopupButtons.r_func[button_index](
                    0, reinterpret_cast<intptr_t>(GameManager_SelectedUnit.Get()));
            }

        } else {
            result = false;
        }

        return result;
    }
}

void GameManager_PunishCheater() {
    for (auto it = UnitsManager_StationaryUnits.Begin(), it_end = UnitsManager_StationaryUnits.End(); it != it_end;
         ++it) {
        if ((*it).GetOrder() == ORDER_EXPLODE) {
            return;
        }
    }

    for (auto it = UnitsManager_MobileAirUnits.Begin(), it_end = UnitsManager_MobileAirUnits.End(); it != it_end;
         ++it) {
        if ((*it).GetOrder() == ORDER_EXPLODE) {
            return;
        }
    }

    for (auto it = UnitsManager_MobileLandSeaUnits.Begin(), it_end = UnitsManager_MobileLandSeaUnits.End();
         it != it_end; ++it) {
        if ((*it).GetOrder() == ORDER_EXPLODE) {
            return;
        }
    }

    for (auto it = UnitsManager_StationaryUnits.Begin(), it_end = UnitsManager_StationaryUnits.End(); it != it_end;
         ++it) {
        if ((*it).team == GameManager_CheaterTeam &&
            OrderGate_AdmitRequest(it->Get(), ORDER_REQUEST_DEATH, ORDER_EXPLODE, ORDER_STATE_EXPLODE)) {
            (*it).FollowUnit();
            UnitsManager_SetNewOrder(it->Get(), ORDER_REQUEST_DEATH, ORDER_EXPLODE, ORDER_STATE_EXPLODE);
            return;
        }
    }

    for (auto it = UnitsManager_MobileLandSeaUnits.Begin(), it_end = UnitsManager_MobileLandSeaUnits.End();
         it != it_end; ++it) {
        if ((*it).team == GameManager_CheaterTeam &&
            OrderGate_AdmitRequest(it->Get(), ORDER_REQUEST_DEATH, ORDER_EXPLODE, ORDER_STATE_EXPLODE)) {
            (*it).FollowUnit();
            UnitsManager_SetNewOrder(it->Get(), ORDER_REQUEST_DEATH, ORDER_EXPLODE, ORDER_STATE_EXPLODE);
            return;
        }
    }

    for (auto it = UnitsManager_MobileAirUnits.Begin(), it_end = UnitsManager_MobileAirUnits.End(); it != it_end;
         ++it) {
        if ((*it).team == GameManager_CheaterTeam &&
            OrderGate_AdmitRequest(it->Get(), ORDER_REQUEST_DEATH, ORDER_EXPLODE, ORDER_STATE_EXPLODE)) {
            (*it).FollowUnit();
            UnitsManager_SetNewOrder(it->Get(), ORDER_REQUEST_DEATH, ORDER_EXPLODE, ORDER_STATE_EXPLODE);
            return;
        }
    }

    GameManager_IsCheater = false;
}

void GameManager_ProcessCheatCodes() {
    int32_t cheat_index;
    bool is_multiplayer_game;

    for (cheat_index = 0; cheat_index < CHEAT_CODE_COUNT; ++cheat_index) {
        if (GameManager_TextInput == GameManager_CheatCodes[cheat_index]) {
            break;
        }
    }

    if (cheat_index >= CHEAT_CODE_COUNT) {
        return;
    }

    is_multiplayer_game = Remote_IsNetworkGame;

    for (int32_t team = PLAYER_TEAM_RED; team < PLAYER_TEAM_MAX - 1; ++team) {
        if (UnitsManager_TeamInfo[team].team_type == TEAM_TYPE_PLAYER && team != GameManager_PlayerTeam) {
            is_multiplayer_game = true;
        }
    }

    if (is_multiplayer_game) {
        if (Remote_IsNetworkGame && GameManager_PlayMode != PLAY_MODE_TURN_BASED) {
            MessageManager_DrawMessage(Message(0xf47b), MESSAGE_BOX_WARNING, MESSAGE_BOX_MODELESS);

        } else {
            MessageManager_DrawMessage(Message(0xabd7), MESSAGE_BOX_WARNING, MESSAGE_BOX_MODELESS);
            GameManager_IsCheater = true;
            GameManager_CheaterTeam = GameManager_PlayerTeam;
        }

    } else if (!GameManager_IsCheater) {
        switch (cheat_index) {
            case CHEAT_CODE_MAXSPY: {
                GameManager_MaxSpy = !GameManager_MaxSpy;

                GameManager_UpdateDrawBounds();
            } break;

            case CHEAT_CODE_MAXSURVEY: {
                GameManager_MaxSurvey = !GameManager_MaxSurvey;

                GameManager_MenuClickSurveyButton(true);
            } break;

            case CHEAT_CODE_MAXSTORAGE: {
                for (auto it = UnitsManager_StationaryUnits.Begin(), it_end = UnitsManager_StationaryUnits.End();
                     it != it_end; ++it) {
                    if ((*it).team == GameManager_PlayerTeam &&
                        ResourceManager_GetUnit((*it).GetUnitType()).GetCargoType() >=
                            Unit::CargoType::CARGO_TYPE_RAW &&
                        ResourceManager_GetUnit((*it).GetUnitType()).GetCargoType() <=
                            Unit::CargoType::CARGO_TYPE_GOLD) {
                        (*it).storage = (*it).GetBaseValues()->GetAttribute(ATTRIB_STORAGE);
                    }
                }

                for (auto it = UnitsManager_MobileLandSeaUnits.Begin(), it_end = UnitsManager_MobileLandSeaUnits.End();
                     it != it_end; ++it) {
                    if ((*it).team == GameManager_PlayerTeam &&
                        ResourceManager_GetUnit((*it).GetUnitType()).GetCargoType() >=
                            Unit::CargoType::CARGO_TYPE_RAW &&
                        ResourceManager_GetUnit((*it).GetUnitType()).GetCargoType() <=
                            Unit::CargoType::CARGO_TYPE_GOLD) {
                        (*it).storage = (*it).GetBaseValues()->GetAttribute(ATTRIB_STORAGE);
                    }
                }

                GameManager_MenuUnitSelect(&*GameManager_SelectedUnit);
            } break;

            case CHEAT_CODE_MAXAMMO: {
                for (auto it = UnitsManager_StationaryUnits.Begin(), it_end = UnitsManager_StationaryUnits.End();
                     it != it_end; ++it) {
                    if ((*it).team == GameManager_PlayerTeam) {
                        (*it).ammo = (*it).GetBaseValues()->GetAttribute(ATTRIB_AMMO);
                    }
                }

                for (auto it = UnitsManager_MobileLandSeaUnits.Begin(), it_end = UnitsManager_MobileLandSeaUnits.End();
                     it != it_end; ++it) {
                    if ((*it).team == GameManager_PlayerTeam) {
                        (*it).ammo = (*it).GetBaseValues()->GetAttribute(ATTRIB_AMMO);
                    }
                }

                for (auto it = UnitsManager_MobileAirUnits.Begin(), it_end = UnitsManager_MobileAirUnits.End();
                     it != it_end; ++it) {
                    if ((*it).team == GameManager_PlayerTeam) {
                        (*it).ammo = (*it).GetBaseValues()->GetAttribute(ATTRIB_AMMO);
                    }
                }

                GameManager_MenuUnitSelect(&*GameManager_SelectedUnit);
            } break;

            case CHEAT_CODE_MAXSUPER: {
                if (GameManager_SelectedUnit != nullptr) {
                    SmartPointer<UnitValues> unit_values(GameManager_SelectedUnit->GetBaseValues());
                    SmartPointer<UnitValues> new_unit_values(new (std::nothrow) UnitValues(*unit_values));
                    UnitValues* selected_unit_values;

                    selected_unit_values =
                        UnitsManager_TeamInfo[GameManager_SelectedUnit->team].team_units->GetBaseUnitValues(
                            GameManager_SelectedUnit->GetUnitType());

                    do {
                        new_unit_values->UpdateVersion();
                        new_unit_values->MarkAsInUse();
                    } while (new_unit_values->GetVersion() < 30);

                    if (new_unit_values->GetAttribute(ATTRIB_ATTACK) <
                        2 * selected_unit_values->GetAttribute(ATTRIB_ATTACK)) {
                        new_unit_values->SetAttribute(ATTRIB_ATTACK,
                                                      2 * selected_unit_values->GetAttribute(ATTRIB_ATTACK));
                    }

                    if (new_unit_values->GetAttribute(ATTRIB_ARMOR) <
                        2 * selected_unit_values->GetAttribute(ATTRIB_ARMOR)) {
                        new_unit_values->SetAttribute(ATTRIB_ARMOR,
                                                      2 * selected_unit_values->GetAttribute(ATTRIB_ARMOR));
                    }

                    if (new_unit_values->GetAttribute(ATTRIB_HITS) <
                        2 * selected_unit_values->GetAttribute(ATTRIB_HITS)) {
                        new_unit_values->SetAttribute(
                            ATTRIB_HITS, std::min(2 * selected_unit_values->GetAttribute(ATTRIB_HITS), UINT16_MAX));
                    }

                    if (new_unit_values->GetAttribute(ATTRIB_SCAN) <
                        2 * selected_unit_values->GetAttribute(ATTRIB_SCAN)) {
                        new_unit_values->SetAttribute(ATTRIB_SCAN, 2 * selected_unit_values->GetAttribute(ATTRIB_SCAN));
                    }

                    if (new_unit_values->GetAttribute(ATTRIB_RANGE) <
                        2 * selected_unit_values->GetAttribute(ATTRIB_RANGE)) {
                        new_unit_values->SetAttribute(ATTRIB_RANGE,
                                                      2 * selected_unit_values->GetAttribute(ATTRIB_RANGE));
                    }

                    if (new_unit_values->GetAttribute(ATTRIB_SPEED) <
                        2 * selected_unit_values->GetAttribute(ATTRIB_SPEED)) {
                        new_unit_values->SetAttribute(
                            ATTRIB_SPEED, std::min(2 * selected_unit_values->GetAttribute(ATTRIB_SPEED), UINT16_MAX));
                    }

                    if (new_unit_values->GetAttribute(ATTRIB_ROUNDS) <
                        2 * selected_unit_values->GetAttribute(ATTRIB_ROUNDS)) {
                        new_unit_values->SetAttribute(ATTRIB_ROUNDS,
                                                      2 * selected_unit_values->GetAttribute(ATTRIB_ROUNDS));
                    }

                    GameManager_SelectedUnit->hits = new_unit_values->GetAttribute(ATTRIB_HITS);

                    if (unit_values->GetAttribute(ATTRIB_ATTACK) != new_unit_values->GetAttribute(ATTRIB_ATTACK) ||
                        unit_values->GetAttribute(ATTRIB_ARMOR) != new_unit_values->GetAttribute(ATTRIB_ARMOR) ||
                        unit_values->GetAttribute(ATTRIB_HITS) != new_unit_values->GetAttribute(ATTRIB_HITS) ||
                        unit_values->GetAttribute(ATTRIB_SCAN) != new_unit_values->GetAttribute(ATTRIB_SCAN) ||
                        unit_values->GetAttribute(ATTRIB_RANGE) != new_unit_values->GetAttribute(ATTRIB_RANGE) ||
                        unit_values->GetAttribute(ATTRIB_SPEED) != new_unit_values->GetAttribute(ATTRIB_SPEED) ||
                        unit_values->GetAttribute(ATTRIB_ROUNDS) != new_unit_values->GetAttribute(ATTRIB_ROUNDS)) {
                        SmartPointer<UnitInfo> new_unit = GameManager_SelectedUnit->MakeCopy();

                        GameManager_SelectedUnit->SetBaseValues(&*new_unit_values);

                        Access_UpdateMapStatus(&*GameManager_SelectedUnit, true);
                        Access_UpdateMapStatus(&*new_unit, false);

                        GameManager_RenderMinimapDisplay = true;

                        GameManager_MenuUnitSelect(&*GameManager_SelectedUnit);

                        if (unit_values->GetAttribute(ATTRIB_SCAN) != new_unit_values->GetAttribute(ATTRIB_SCAN) ||
                            unit_values->GetAttribute(ATTRIB_RANGE) != new_unit_values->GetAttribute(ATTRIB_RANGE)) {
                            int32_t radius = std::max(new_unit_values->GetAttribute(ATTRIB_SCAN),
                                                      new_unit_values->GetAttribute(ATTRIB_RANGE)) *
                                             GFX_MAP_TILE_SIZE;
                            Rect bounds;
                            int32_t unit_size;

                            if (GameManager_SelectedUnit->flags & BUILDING) {
                                unit_size = GFX_MAP_TILE_SIZE;

                            } else {
                                unit_size = GFX_MAP_TILE_SIZE / 2;
                            }

                            bounds.ulx = (GameManager_SelectedUnit->grid_x * GFX_MAP_TILE_SIZE) + unit_size;
                            bounds.uly = (GameManager_SelectedUnit->grid_y * GFX_MAP_TILE_SIZE) + unit_size;

                            bounds.lrx = bounds.ulx + radius + 1;
                            bounds.lry = bounds.uly + radius + 1;
                            bounds.ulx -= radius + 1;
                            bounds.uly -= radius + 1;

                            GameManager_AddDrawBounds(&bounds);
                        }
                    }
                }
            } break;
        }
    }
}

void GameManager_InitUnitsAndGameState() {
    GameManager_IsCheater = false;

    ResourceManager_FreeResources();
    WindowManager_ScaleResources();
    WindowManager_LoadPalette(FRAMEPIC);

    UnitsManager_InitPopupMenus();

    for (int32_t i = PLAYER_TEAM_RED; i < PLAYER_TEAM_MAX; ++i) {
        ResourceManager_InitClanUnitValues(i);
    }

    for (int32_t i = PLAYER_TEAM_RED; i < PLAYER_TEAM_MAX - 1; ++i) {
        GameManager_MultiChatTargets[i] = 1;
    }

    for (uint32_t i = 0; i < sizeof(GameManager_MenuItems) / sizeof(struct MenuGuiItem); ++i) {
        GameManager_MenuItems[i].disabled = false;
    }

    if (Remote_IsNetworkGame) {
        Randomizer_SetSeed(time(nullptr));
    } else {
        Remote_RngSeed = Headless_GetSeed(time(nullptr));
        Randomizer_SetSeed(Remote_RngSeed);
    }

    Gfx_MapBrightness = 0xFF;
    Remote_UpdatePauseTimer = 0;

    GameManager_DisableMapRendering = false;

    GameManager_DisplayButtonLock = false;
    GameManager_DisplayButtonScan = false;
    GameManager_DisplayButtonRange = false;
    GameManager_DisplayButtonGrid = false;
    GameManager_DisplayButtonSurvey = false;
    GameManager_DisplayButtonStatus = false;
    GameManager_DisplayButtonColors = false;
    GameManager_DisplayButtonHits = false;
    GameManager_DisplayButtonAmmo = false;
    GameManager_DisplayButtonNames = false;
    GameManager_DisplayButtonMinimap2x = false;
    GameManager_DisplayButtonMinimapTnt = false;

    TacticalOverlay_Init();

    GameManager_HumanPlayerCount = 0;
    GameManager_ComputerCount = 0;
    GameManager_LandedComputerCount = 0;
    GameManager_RequestMenuExit = false;

    GameManager_SiteSelectReleaseEvent = false;
    GameManager_WrapUpGame = false;
    GameManager_IsTurnTimerActive = true;
    GameManager_RenderState = 0;
    GameManager_RenderEnable = false;
    MessageManager_MessageBox_IsActive = false;
    GameManager_PlayFlic = false;
    GameManager_Progress1 = false;

    GameManager_MaxSurvey = false;
    GameManager_MaxSpy = false;

    QuickBuild_MenuActive = false;

    GameManager_AllVisible = ResourceManager_GetSettings()->GetNumericValue("all_visible");
    GameManager_RealTime = ResourceManager_GetSettings()->GetNumericValue("real_time");
    GameManager_PlayMode = ResourceManager_GetSettings()->GetNumericValue("play_mode");
    GameManager_FastMovement = ResourceManager_GetSettings()->GetNumericValue("fast_movement");

#if !defined(NDEBUG)
    GameManager_TimerMode = ResourceManager_GetSettings()->GetNumericValue("timer_mode");
#endif /* !defined(NDEBUG) */

    GameManager_ArrowKeyFlags = 0;

    GameManager_TurnCounter = 1;

    GameManager_MapViewCenter.x = 0;
    GameManager_MapViewCenter.y = 0;

    GameManager_SelectedUnit = nullptr;

    GameManager_PopupButtons.popup_count = 0;

    GameManager_TurnTimerImageNormal = nullptr;
    GameManager_TurnTimerImageScaled = nullptr;
    GameManager_TurnTimerValue = 0;

    GameManager_SpottedEnemyPosition.x = -1;
    GameManager_SpottedEnemyPosition.y = -1;

    GameManager_LockedUnits.Clear();

    SaveLoadMenu_SaveSlot = 10;
}

bool GameManager_InitGame() {
    GameManager_IsMapInitialized = false;

    if (Remote_IsNetworkGame) {
        Randomizer_SetSeed(time(nullptr));
    } else {
        ResourceManager_InitTeamInfo();
    }

    if (!ResourceManager_InitInGameAssets(ResourceManager_GetSettings()->GetNumericValue("world"))) {
        return false;
    }

    for (int32_t i = PLAYER_TEAM_RED; i < PLAYER_TEAM_MAX - 1; ++i) {
        UnitsManager_TeamInfo[i].team_type =
            ResourceManager_GetSettings()->GetNumericValue(menu_team_player_setting[i]);

        if (UnitsManager_TeamInfo[i].team_type != TEAM_TYPE_REMOTE) {
            UnitsManager_TeamInfo[i].enemy_halt = ResourceManager_GetSettings()->GetNumericValue("enemy_halt") != 0;
        }

        ResourceManager_InitHeatMaps(i);
    }

    ResourceManager_InitHeatMaps(PLAYER_TEAM_ALIEN);
    UnitsManager_InitDelayedReactionsTeam();
    GameManager_UpdateHumanPlayerCount();

    GameManager_PlayerTeam = PLAYER_TEAM_ALIEN;

    for (int32_t i = PLAYER_TEAM_MAX - 1; i >= PLAYER_TEAM_RED; --i) {
        if (UnitsManager_TeamInfo[i].team_type == TEAM_TYPE_PLAYER && !GameManager_PlayerMissionSetup(i)) {
            return false;
        }
    }

    if (GameManager_HumanPlayerCount && !GameManager_HandleProximityOverlaps()) {
        return false;
    }

    for (int32_t i = PLAYER_TEAM_RED; i < PLAYER_TEAM_MAX - 1; ++i) {
        if (UnitsManager_TeamInfo[i].team_type == TEAM_TYPE_COMPUTER) {
            if (UnitsManager_TeamInfo[GameManager_PlayerTeam].team_type == TEAM_TYPE_NONE) {
                GameManager_PlayerTeam = i;
            }

            if (!GameManager_IsMapInitialized) {
                GameManager_InitMap();
            }

            ++GameManager_ComputerCount;

            if (Ai_SetupStrategy(i)) {
                ++GameManager_LandedComputerCount;

                if (Remote_IsNetworkGame) {
                    Remote_SendNetPacket_12(i);
                }

            } else {
                ResourceManager_GetSettings()->SetNumericValue(menu_team_player_setting[i], TEAM_TYPE_NONE);
            }
        }
    }

    if (UnitsManager_TeamInfo[GameManager_PlayerTeam].team_type == TEAM_TYPE_NONE) {
        DialogMenu_Menu(_(3b8c));

        return false;
    }

    GameManager_PopulateMapWithResources();
    GameManager_PopulateMapWithAlienUnits(ResourceManager_GetSettings()->GetNumericValue("alien_seperation"),
                                          ResourceManager_GetSettings()->GetNumericValue("alien_unit_value"));

    for (int32_t i = PLAYER_TEAM_RED; i < PLAYER_TEAM_MAX - 1; ++i) {
        if (UnitsManager_TeamInfo[i].team_type != TEAM_TYPE_NONE) {
            if (!GameManager_IsMapInitialized) {
                GameManager_InitMap();
            }

            GameManager_ProcessTeamMissionSupplyUnits(i);
        }
    }

    GameManager_MapViewCenter = UnitsManager_TeamMissionSupplies[GameManager_PlayerTeam].starting_position;
    UnitsManager_TeamInfo[GameManager_PlayerTeam].camera_position = GameManager_MapViewCenter;

    return true;
}

Color* GameManager_MenuFadeOut(int32_t time_limit) {
    Color* palette;

    palette = new (std::nothrow) Color[PALETTE_STRIDE * PALETTE_SIZE];
    memcpy(palette, WindowManager_ColorPalette, PALETTE_STRIDE * PALETTE_SIZE);
    GameManager_MenuDeinitDisplayControls();
    WindowManager_FadeOut(time_limit);
    GameManager_FillOrRestoreWindow(WINDOW_MAIN_WINDOW, COLOR_BLACK, true);

    return palette;
}

void GameManager_InitLandingSequenceMenu(bool enable_controls) { GameManager_LandingSequence.Init(enable_controls); }

UnitInfo* GameManager_GetFirstRelevantUnit(uint16_t team) {
    UnitInfo* unit;

    unit = Access_GetFirstMiningStation(team);

    if (!unit) {
        unit = Access_GetFirstActiveUnit(GameManager_PlayerTeam, UnitsManager_MobileLandSeaUnits);
    }

    if (!unit) {
        unit = Access_GetFirstActiveUnit(GameManager_PlayerTeam, UnitsManager_MobileAirUnits);
    }

    if (!unit) {
        unit = Access_GetFirstActiveUnit(GameManager_PlayerTeam, UnitsManager_StationaryUnits);
    }

    return unit;
}

bool GameManager_IsUnitNextToPosition(UnitInfo* unit, int32_t grid_x, int32_t grid_y) {
    int32_t grid_size;
    bool result;

    if (unit->flags & BUILDING) {
        grid_size = 2;

    } else {
        grid_size = 1;
    }

    if (unit->grid_x - 1 <= grid_x && unit->grid_x + grid_size >= grid_x && unit->grid_y - 1 <= grid_y &&
        unit->grid_y + grid_size >= grid_y) {
        result = true;

    } else {
        result = false;
    }

    return result;
}

bool GameManager_IsInteractable(UnitInfo* unit) {
    bool result;

    if (unit->IsOnSentry() || unit->GetOrder() == ORDER_IDLE || unit->IsDisabled() ||
        unit->GetOrder() == ORDER_EXPLODE || unit->GetOrderState() == ORDER_STATE_DESTROY ||
        unit->GetOrderState() == ORDER_STATE_READY_TO_EXECUTE_ORDER) {
        result = false;

    } else if (unit->GetOrder() == ORDER_BUILD || unit->GetOrder() == ORDER_CLEAR) {
        result = unit->GetOrderState() == ORDER_STATE_SELECT_SITE;

    } else if (unit->speed) {
        result = true;

    } else {
        ResourceID unit_type = unit->GetUnitType();
        int16_t grid_x = unit->grid_x;
        int16_t grid_y = unit->grid_y;
        SmartPointer<UnitValues> unit_values(unit->GetBaseValues());

        if (unit->shots > 0 && Access_FindReachableSpot(unit_type, unit, &grid_x, &grid_y,
                                                        unit_values->GetAttribute(ATTRIB_RANGE), 0, 1)) {
            result = true;

        } else if ((unit_type == SPLYTRCK || unit_type == CARGOSHP || unit_type == FUELTRCK || unit_type == GOLDTRCK ||
                    unit_type == REPAIR) &&
                   unit->storage && GameManager_IsUnitNextToPosition(unit, grid_x, grid_y)) {
            result = true;

        } else {
            result = false;
        }
    }

    return result;
}

void GameManager_UpdateHumanPlayerCount() {
    GameManager_HumanPlayerCount = 0;

    for (int32_t i = PLAYER_TEAM_RED; i < PLAYER_TEAM_MAX - 1; ++i) {
        if (UnitsManager_TeamInfo[i].team_type == TEAM_TYPE_PLAYER) {
            ++GameManager_HumanPlayerCount;
        }
    }

    if (GameManager_HumanPlayerCount > 1) {
        GameManager_PlayMode = PLAY_MODE_TURN_BASED;

    } else {
        GameManager_HumanPlayerCount = 0;
    }
}

void GameManager_MenuAnimateDisplayControls() {
    WindowInfo* top_window;
    WindowInfo* bottom_window;
    uint64_t time_stamp;

    top_window = WindowManager_GetWindow(WINDOW_TOP_INSTRUMENTS_WINDOW);
    bottom_window = WindowManager_GetWindow(WINDOW_BOTTOM_INSTRUMENTS_WINDOW);

    for (int32_t i = 0; i < 5; ++i) {
        time_stamp = timer_get();
        WindowManager_LoadSimpleImage(static_cast<ResourceID>(PNLSEQ_1 + i), top_window->window.ulx,
                                      top_window->window.uly, true);
        win_draw_rect(top_window->id, &top_window->window);

        if (static_cast<ResourceID>(BPNLSQ_1 + i) <= BPNLSQ_4) {
            WindowManager_LoadSimpleImage(static_cast<ResourceID>(BPNLSQ_1 + i), bottom_window->window.ulx,
                                          bottom_window->window.uly, true);
            win_draw_rect(bottom_window->id, &bottom_window->window);
        }

        process_bk();

        while ((timer_get() - time_stamp) < TIMER_FPS_TO_MS(24)) {
            SDL_Delay(1);
        }
    }
}

bool GameManager_LoadGame(int32_t save_slot, Color* palette_buffer) {
    WindowInfo* window = WindowManager_GetWindow(WINDOW_MAIN_WINDOW);
    bool load_successful;

    WindowManager_FadeOut(0);
    GameManager_FillOrRestoreWindow(WINDOW_MAIN_WINDOW, COLOR_BLACK, true);
    memcpy(WindowManager_ColorPalette, palette_buffer, PALETTE_STRIDE * PALETTE_SIZE);
    delete[] palette_buffer;

    load_successful = false;

    if (save_slot) {
        // cheats active in the game left behind do not carry over into the loaded one
        GameManager_MaxSpy = false;
        GameManager_MaxSurvey = false;

        if (GameManager_SelectedUnit != nullptr) {
            ResourceManager_GetSoundManager().PlaySfx(&*GameManager_SelectedUnit, Unit::SFX_TYPE_INVALID);
        }

        MessageManager_ClearMessageBox();

        GameManager_PlayFlic = false;
        GameManager_GameState = GAME_STATE_10_LOAD_GAME;

        ORDER_LOG_GAME_END();

        UnitsManager_GroundCoverUnits.Clear();
        UnitsManager_MobileLandSeaUnits.Clear();
        UnitsManager_ParticleUnits.Clear();
        UnitsManager_StationaryUnits.Clear();
        UnitsManager_MobileAirUnits.Clear();

        Hash_UnitHash.Clear();
        Hash_MapHash.Clear();

        Ai_Init();

        ResourceManager_GetPathsManager().Clear();

        GameManager_LockedUnits.Clear();
        GameManager_TempTape = nullptr;

        {
            const auto mission = ResourceManager_GetMissionManager()->GetMission();
            const auto mission_category = mission->GetCategory();
            const auto filepath = mission->GetMission();

            if (mission_category != MISSION_CATEGORY_CAMPAIGN) {
                SaveLoadMenu_SaveSlot = save_slot;
            }

            if (SaveLoad_Load(filepath, mission_category, true, Remote_IsNetworkGame)) {
                GameManager_UpdateDrawBounds();
                Access_UpdateVisibilityStatus(GameManager_AllVisible, false);

                load_successful = true;

                // Update human player count to properly detect hot-seat and multi-player games
                GameManager_UpdateHumanPlayerCount();

                if (GameManager_IsCheater) {
                    bool is_multiplayer_game = Remote_IsNetworkGame;

                    for (int32_t team = PLAYER_TEAM_RED; team < PLAYER_TEAM_MAX - 1; ++team) {
                        if (UnitsManager_TeamInfo[team].team_type == TEAM_TYPE_PLAYER &&
                            team != GameManager_PlayerTeam) {
                            is_multiplayer_game = true;
                            break;
                        }
                    }

                    if (is_multiplayer_game) {
                        MessageManager_DrawMessage(Message(0xabd7), MESSAGE_BOX_WARNING, MESSAGE_BOX_MODELESS);
                    }
                }

            } else {
                load_successful = false;
            }
        }

        if (load_successful) {
            GameManager_LogGameStart();

            if (Remote_IsNetworkGame) {
                Remote_WaitBeginTurnAcknowledge();
            }

            GameManager_LandingSequence.OpenPanel();
        }
    }

    if (!load_successful) {
        WindowManager_LoadBigImage(FRAMEPIC, window, window->width, false, true, -1, -1, false, true);
        GameManager_MenuInitButtons(false);
        GameManager_MenuDeinitButtons();
        win_draw(window->id);
    }

    if (load_successful) {
        GameManager_UpdateMainMapView(MAP_VIEW_ZOOM, 4, 0);

    } else {
        GameManager_UpdateMainMapView(MAP_VIEW_ZOOM, Gfx_ZoomLevel, 0);
    }

    GameManager_ProcessTick(true);

    WindowManager_FadeIn(0);

    ResourceManager_GetSoundManager().PlayMusic(
        static_cast<ResourceID>(ResourceManager_GetSettings()->GetNumericValue("world") / 6 + SNOW_MSC), true);

    GameManager_MenuAnimateDisplayControls();
    GameManager_MenuInitDisplayControls();

    if (load_successful) {
        GameManager_UpdatePanelButtons(GameManager_PlayerTeam);
    }

    if (GameManager_SelectedUnit != nullptr) {
        GameManager_EnableMainMenu(&*GameManager_SelectedUnit);

    } else {
        GameManager_EnableMainMenu(nullptr);
    }

    GameManager_DrawTurnCounter(GameManager_TurnCounter);
    GameManager_DrawTurnTimer(GameManager_TurnTimerValue);

    Frame_RestartTicks();

    return load_successful;
}

void GameManager_NotifyEvent(UnitInfo* unit, int32_t event) {
    Message message("");
    ResourceID resource_id1;
    ResourceID resource_id2;

    resource_id1 = INVALID_ID;

    GameManager_UnknownUnit3 = unit;

    GameManager_SpottedEnemyPosition.x = unit->grid_x;
    GameManager_SpottedEnemyPosition.y = unit->grid_y;

    switch (event) {
        case 0: {
            message = Message(0xa2a6);

            if (!GameManager_IsInsideMapView(unit) && timer_elapsed_time(GameManager_NotifyTimeout) > 5000) {
                resource_id1 = V_M070;
                resource_id2 = V_F071;
            }

            GameManager_NotifyTimeout = timer_get();

        } break;

        case 1: {
            if (unit->hits) {
                message = Message(0xfd20);

                if (!GameManager_IsInsideMapView(unit)) {
                    resource_id1 = V_M229;
                    resource_id2 = V_F232;
                }

            } else if (GameManager_IsInsideMapView(unit)) {
                message = Message(0x2bb5);

            } else {
                message = Message(0x73cc);

                GameManager_UnknownUnit3 = nullptr;

                resource_id1 = V_M234;
                resource_id2 = V_F236;
            }
        } break;

        case 2: {
            message = Message(0x3206);

            resource_id1 = V_M243;
            resource_id2 = V_F243;
        } break;

        case 3: {
            message = Message(0x20c3);

            resource_id1 = V_M249;
            resource_id2 = V_F249;
        } break;

        case 4: {
            message = Message(0xf900);

            resource_id1 = V_M012;
            resource_id2 = V_F012;
        } break;

        case 5: {
            message = Message(0xeb6c);

            resource_id1 = V_M012;
            resource_id2 = V_F012;
        } break;
    }

    message.AddUnit("unit", unit->GetMessageUnit());

    MessageManager_DrawMessage(message, MESSAGE_BOX_NOTICE, unit, GameManager_SpottedEnemyPosition);

    if (resource_id1 != INVALID_ID) {
        ResourceManager_GetSoundManager().PlayVoice(resource_id1, resource_id2);
    }
}

void GameManager_SelectBuildSite(UnitInfo* unit) {
    while (unit->GetOrderState() == ORDER_STATE_IN_TRANSITION) {
        GameManager_ProcessTick(false);
    }

    MessageManager_ClearMessageBox();

    if (unit->GetOrderState() == ORDER_STATE_SELECT_SITE) {
        ResourceManager_GetSoundManager().PlayVoice(V_M049, V_F050, -1);

        SDL_assert(GameManager_TempTape != nullptr);

        UnitsManager_DestroyUnit(&*GameManager_TempTape, false);
        GameManager_TempTape = nullptr;

        unit->GetBuildList().Clear();
        unit->RestoreOrders();

    } else {
        UnitsManager_SetNewOrder(unit, ORDER_REQUEST_COMMAND, ORDER_BUILD, ORDER_STATE_BUILD_CANCEL,
                                 {.move_to = Point(unit->grid_x, unit->grid_y)});

        if (GameManager_SelectedUnit == unit) {
            ResourceManager_GetSoundManager().PlaySfx(unit, Unit::SFX_TYPE_POWER_CONSUMPTION_END);
        }
    }

    GameManager_MenuUnitSelect(unit);
}

/* Ends the build site selection under way, whichever unit is selected. The selection of a dying unit, beneath its
 * explosion and then on top until the removal, loses its tape and its list.
 */
void GameManager_ManagePlayerAction() {
    if (GameManager_TempTape != nullptr) {
        SmartPointer<UnitInfo> unit(GameManager_TempTape->GetParent());

        if (unit->GetOrderState() == ORDER_STATE_SELECT_SITE) {
            GameManager_SelectBuildSite(&*unit);

        } else {
#if !defined(NDEBUG)
            SDL_assert(OrderGate_GetPhase(&*unit) == ORDER_PHASE_DYING);
#endif /* !defined(NDEBUG) */

            UnitsManager_DestroyUnit(&*GameManager_TempTape, false);
            GameManager_TempTape = nullptr;

            unit->GetBuildList().Clear();
        }
    }
}

/* How much wider than their picture the popup buttons have to be for their captions. */
int32_t GameManager_GetPopupButtonGrowth(int32_t width) {
    int32_t caption_width = 0;
    int32_t result = 0;

    for (int32_t i = 0; i < GameManager_PopupButtons.popup_count; ++i) {
        caption_width = std::max(caption_width, Text_GetWidth(GameManager_PopupButtons.caption[i]));
    }

    if (caption_width > width - 6) {
        // the stripes of the picture repeat every 4 columns
        result = (caption_width + 10 - width + 3) / 4 * 4;
    }

    return result;
}

bool GameManager_InitPopupButtons(UnitInfo* unit) {
    WindowInfo* main_map_window;
    WindowInfo* popups_window;
    bool result;

    main_map_window = WindowManager_GetWindow(WINDOW_MAIN_MAP);
    popups_window = WindowManager_GetWindow(WINDOW_POPUP_BUTTONS);

    if (GameManager_IsPopupAdmitted(unit) && GameManager_IsInsideMapView(unit)) {
        GameManager_PopupButtons.popup_count = 0;
        UnitsManager_InitPopup(unit, &GameManager_PopupButtons);

        if (GameManager_PopupButtons.popup_count) {
            struct ImageSimpleHeader* image;
            int32_t growth;
            int32_t ulx;
            int32_t uly;

            image = reinterpret_cast<struct ImageSimpleHeader*>(ResourceManager_LoadResource(UNTBTN_U));

            Text_SetFont(GNW_TEXT_FONT_2);

            growth = GameManager_GetPopupButtonGrowth(image->width);

            GameManager_PopupButtons.width = image->width + growth + 6;
            GameManager_PopupButtons.height =
                image->height * GameManager_PopupButtons.popup_count + (GameManager_PopupButtons.popup_count + 1) * 3;

            ulx = (((unit->x + 32) * GFX_SCALE_DENOMINATOR) / Gfx_MapScalingFactor) - Gfx_MapWindowUlx;
            uly = ((unit->y * GFX_SCALE_DENOMINATOR) / Gfx_MapScalingFactor) - Gfx_MapWindowUly -
                  (GameManager_PopupButtons.height / 2);

            ulx += main_map_window->window.ulx;

            if ((GameManager_PopupButtons.width + ulx) > main_map_window->window.lrx) {
                ulx -= GameManager_PopupButtons.width + Gfx_ZoomLevel;
            }

            uly += main_map_window->window.uly;

            if (uly < main_map_window->window.uly) {
                uly = main_map_window->window.uly;

            } else if ((GameManager_PopupButtons.height + uly) > main_map_window->window.lry) {
                uly = main_map_window->window.lry - GameManager_PopupButtons.height;
            }

            popups_window->window.ulx = ulx;
            popups_window->window.uly = uly;
            popups_window->window.lrx = popups_window->window.ulx + GameManager_PopupButtons.width;
            popups_window->window.lry = popups_window->window.uly + GameManager_PopupButtons.height;

            GameManager_PopupButtons.ulx = ulx;
            GameManager_PopupButtons.uly = uly;

            ulx += 3;
            uly += 3;

            for (int32_t i = 0; i < GameManager_PopupButtons.popup_count; ++i) {
                Button* button;
                ResourceID image_up;
                ResourceID image_down;

                if (GameManager_PopupButtons.state[i]) {
                    image_up = UNTBTN_D;
                    image_down = UNTBTN_U;
                } else {
                    image_up = UNTBTN_U;
                    image_down = UNTBTN_D;
                }

                button = new (std::nothrow) Button(image_up, image_down, ulx + growth, uly);

                button->Widen(growth);
                button->SetFlags(0x20);
                button->SetCaption(GameManager_PopupButtons.caption[i], -1, 2);
                button->SetRFunc(GameManager_PopupButtons.r_func[i], reinterpret_cast<intptr_t>(unit));
                button->RegisterButton(main_map_window->id);
                button->Enable();

                GameManager_PopupButtons.buttons[i] = button;
                uly += image->height + 3;
            }

            win_draw_rect(main_map_window->id, &popups_window->window);

            result = true;

        } else {
            result = false;
        }

    } else {
        result = false;
    }

    return result;
}

void GameManager_DeinitPopupButtons(bool clear_mouse_events) {
    if (GameManager_PopupButtons.popup_count) {
        WindowInfo* popups;
        WindowInfo* main_map;
        WindowInfo* main_window;
        Image* image;
        Rect bounds;

        main_window = WindowManager_GetWindow(WINDOW_MAIN_WINDOW);
        image = new (std::nothrow) Image(GameManager_PopupButtons.ulx, GameManager_PopupButtons.uly,
                                         GameManager_PopupButtons.width, GameManager_PopupButtons.height);

        image->Copy(main_window);

        for (int32_t i = 0; i < GameManager_PopupButtons.popup_count; ++i) {
            delete GameManager_PopupButtons.buttons[i];
        }

        image->Write(main_window);
        delete image;

        main_map = WindowManager_GetWindow(WINDOW_MAIN_MAP);
        popups = WindowManager_GetWindow(WINDOW_POPUP_BUTTONS);

        bounds.ulx = (((popups->window.ulx - main_map->window.ulx) * Gfx_MapScalingFactor) / GFX_SCALE_DENOMINATOR) +
                     GameManager_MapWindowDrawBounds.ulx;
        bounds.uly = (((popups->window.uly - main_map->window.uly) * Gfx_MapScalingFactor) / GFX_SCALE_DENOMINATOR) +
                     GameManager_MapWindowDrawBounds.uly;
        bounds.lrx =
            (((popups->window.lrx - main_map->window.ulx) * Gfx_MapScalingFactor) / GFX_SCALE_DENOMINATOR) + bounds.ulx;
        bounds.lry =
            (((popups->window.lry - main_map->window.uly) * Gfx_MapScalingFactor) / GFX_SCALE_DENOMINATOR) + bounds.uly;

        GameManager_AddDrawBounds(&bounds);

        popups->window.ulx = -1;
        popups->window.uly = -1;
        popups->window.lrx = -1;
        popups->window.lry = -1;

        GameManager_PopupButtons.popup_count = 0;

        if (clear_mouse_events) {
            MouseEvent::Clear();
        }
    }
}

void GameManager_UpdateGridCenterOffset(bool minimap_zoom_state) {
    if (minimap_zoom_state) {
        if (GameManager_MapViewCenter.x <= GameManager_GridCenterOffset.x) {
            GameManager_GridCenterOffset.x -= 4;

        } else if (GameManager_MapViewCenter.x >=
                   GameManager_GridCenterOffset.x + (ResourceManager_MapSize.x / 2 - 1)) {
            GameManager_GridCenterOffset.x += 4;
        }

        if (GameManager_MapViewCenter.y <= GameManager_GridCenterOffset.y) {
            GameManager_GridCenterOffset.y -= 4;

        } else if (GameManager_MapViewCenter.y >=
                   GameManager_GridCenterOffset.y + (ResourceManager_MapSize.y / 2 - 1)) {
            GameManager_GridCenterOffset.y += 4;
        }

    } else {
        GameManager_GridCenterOffset.x = GameManager_MapViewCenter.x - (ResourceManager_MapSize.x / 4);
        GameManager_GridCenterOffset.y = GameManager_MapViewCenter.y - (ResourceManager_MapSize.y / 4);
    }

    GameManager_GridCenterOffset.x =
        std::min((ResourceManager_MapSize.x / 2), std::max(0, static_cast<int32_t>(GameManager_GridCenterOffset.x)));

    GameManager_GridCenterOffset.y =
        std::min((ResourceManager_MapSize.y / 2), std::max(0, static_cast<int32_t>(GameManager_GridCenterOffset.y)));
}

void GameManager_UpdatePanelButtons(uint16_t team) {
    CTInfo* team_info;

    team_info = &UnitsManager_TeamInfo[team];

    Gfx_ZoomLevel = team_info->zoom_level;

    GameManager_UpdateMainMapView(MAP_VIEW_ZOOM, Gfx_ZoomLevel, 0);
    GameManager_UpdateMainMapView(MAP_VIEW_CENTER, team_info->camera_position.x, team_info->camera_position.y);

    if (team_info->selected_unit != nullptr && team_info->selected_unit->hits) {
        GameManager_MenuUnitSelect(&*team_info->selected_unit);

    } else {
        GameManager_SelectNextUnit(1);
    }

    GameManager_MenuClickSurveyButton(team_info->display_button_survey);
    GameManager_MenuClickStatusButton(team_info->display_button_status);
    GameManager_MenuClickColorsButton(team_info->display_button_colors);
    GameManager_MenuClickHitsButton(team_info->display_button_hits);
    GameManager_MenuClickAmmoButton(team_info->display_button_ammo);
    GameManager_MenuClickNamesButton(team_info->display_button_names);
    GameManager_MenuClickRangeButton(team_info->display_button_range);
    GameManager_MenuClickScanButton(team_info->display_button_scan);
    GameManager_MenuClickGridButton(team_info->display_button_grid);
    GameManager_MenuClickMinimap2xButton(team_info->display_button_minimap_2x);
    GameManager_MenuClickMinimapTntButton(team_info->display_button_minimap_tnt);
    GameManager_MenuClickLockButton(GameManager_DisplayButtonLock);
}

/* Sets the state of a button of the main panel. While the landing site is chosen the panel does not exist yet, its
 * buttons get their states when it appears.
 */
void GameManager_SetPanelButtonState(int32_t item, bool rest_state) {
    GameManager_MenuItems[item].disabled = rest_state;

    if (GameManager_DisplayControlsInitialized) {
        GameManager_MenuItems[item].button->SetRestState(rest_state);
    }
}

void GameManager_MenuClickLockButton(bool rest_state) {
    GameManager_DisplayButtonLock = rest_state;

    GameManager_SetPanelButtonState(MENU_GUI_ITEM_LOCK_BUTTON, rest_state);

    if (rest_state && GameManager_SelectedUnit != nullptr && GameManager_SelectedUnit->team != GameManager_PlayerTeam &&
        GameManager_LockedUnits.Find(*GameManager_SelectedUnit) == GameManager_LockedUnits.End()) {
        GameManager_LockedUnits.PushBack(*GameManager_SelectedUnit);
    }

    if (GameManager_DisplayButtonLock && !GameManager_DisplayButtonScan && !GameManager_DisplayButtonRange) {
        GameManager_MenuClickScanButton(true);
        GameManager_MenuClickRangeButton(true);
    }

    GameManager_UpdateDrawBounds();
}

void GameManager_MenuClickReportButton() {
    GameManager_SetPanelButtonState(MENU_GUI_ITEM_REPORTS_BUTTON, false);
    GameManager_DisableMainMenu();
    ReportMenu_Menu();
    Text_SetFont(GNW_TEXT_FONT_5);
    GameManager_EnableMainMenu(&*GameManager_SelectedUnit);
}

void GameManager_MenuClickStatusButton(bool rest_state) {
    GameManager_DisplayButtonStatus = rest_state;
    GameManager_SetPanelButtonState(MENU_GUI_ITEM_STATUS_BUTTON, rest_state);
    GameManager_UpdateDrawBounds();
}

void GameManager_MenuClickRangeButton(bool rest_state) {
    GameManager_DisplayButtonRange = rest_state;
    GameManager_SetPanelButtonState(MENU_GUI_ITEM_RANGE_BUTTON, rest_state);
    GameManager_UpdateDrawBounds();
}

void GameManager_MenuClickColorsButton(bool rest_state) {
    GameManager_DisplayButtonColors = rest_state;
    GameManager_SetPanelButtonState(MENU_GUI_ITEM_COLORS_BUTTON, rest_state);
    GameManager_UpdateDrawBounds();
}

void GameManager_MenuClickHitsButton(bool rest_state) {
    GameManager_DisplayButtonHits = rest_state;
    GameManager_SetPanelButtonState(MENU_GUI_ITEM_HITS_BUTTON, rest_state);
    GameManager_UpdateDrawBounds();
}

void GameManager_MenuClickNamesButton(bool rest_state) {
    GameManager_DisplayButtonNames = rest_state;
    GameManager_SetPanelButtonState(MENU_GUI_ITEM_NAMES_BUTTON, rest_state);
    GameManager_UpdateDrawBounds();
}

void GameManager_MenuClickAmmoButton(bool rest_state) {
    GameManager_DisplayButtonAmmo = rest_state;
    GameManager_SetPanelButtonState(MENU_GUI_ITEM_AMMO_BUTTON, rest_state);
    GameManager_UpdateDrawBounds();
}

void GameManager_MenuClickMinimap2xButton(bool rest_state) {
    GameManager_DisplayButtonMinimap2x = rest_state;
    GameManager_SetPanelButtonState(MENU_GUI_ITEM_2X_MINIMAP_BUTTON, rest_state);
    GameManager_UpdateDrawBounds();
}

void GameManager_MenuClickMinimapTntButton(bool rest_state) {
    GameManager_DisplayButtonMinimapTnt = rest_state;
    GameManager_SetPanelButtonState(MENU_GUI_ITEM_TNT_MINIMAP_BUTTON, rest_state);
    GameManager_UpdateDrawBounds();
}

void GameManager_MenuClickHelpButton() {
    if (GameManager_GameState == GAME_STATE_7_SITE_SELECT) {
        HelpMenu_Menu("SITE_SELECT_SETUP", WINDOW_MAIN_MAP);
    } else {
        GameManager_SetPanelButtonState(MENU_GUI_ITEM_HELP_BUTTON, false);

        HelpMenu_Menu("GAME_SCREEN_SETUP", WINDOW_MAIN_MAP);
    }
}

void GameManager_MenuClickPlayFlicButton() {
    GameManager_PlayFlic = true;
    GameManager_SetPanelButtonState(MENU_GUI_ITEM_PLAY_BUTTON, false);
}

void GameManager_MenuClickPauseFlicButton() {
    GameManager_PlayFlic = false;
    GameManager_SetPanelButtonState(MENU_GUI_ITEM_PAUSE_BUTTON, false);
}

void GameManager_MenuClickFindButton() {
    GameManager_SetPanelButtonState(MENU_GUI_ITEM_CENTER_BUTTON, false);

    if (GameManager_SelectedUnit != nullptr) {
        GameManager_UpdateMainMapView(MAP_VIEW_CENTER, GameManager_SelectedUnit->grid_x,
                                      GameManager_SelectedUnit->grid_y);
    } else {
        GameManager_SelectNextUnit(1);
    }

    if (GameManager_DisplayButtonMinimap2x) {
        GameManager_UpdateGridCenterOffset(false);
    }
}

void GameManager_MenuClickScanButton(bool rest_state) {
    GameManager_DisplayButtonScan = rest_state;
    GameManager_SetPanelButtonState(MENU_GUI_ITEM_SCAN_BUTTON, rest_state);
    GameManager_UpdateDrawBounds();
}

void GameManager_MenuClickChatGoalButton() {
    GameManager_SetPanelButtonState(MENU_GUI_ITEM_CHAT_BUTTON, false);

    if (Remote_IsNetworkGame) {
        GameManager_DisableMainMenu();
        ChatMenu_Menu(GameManager_PlayerTeam);
        GameManager_EnableMainMenu(&*GameManager_SelectedUnit);

    } else {
        const auto mission = ResourceManager_GetMissionManager().get()->GetMission();
        const auto mission_category = mission->GetCategory();

        if (mission->GetDescription().length()) {
            const auto mission_goal = std::format("{}\n\n{}", mission->GetTitle(), mission->GetDescription());

            MessageManager_DrawMessage(Message(mission_goal), MESSAGE_BOX_INFO, MESSAGE_BOX_MODAL);
        }
    }
}

/* Shows what keeps its text on the screen in the language that the game has changed to. The panel of the selected unit
 * follows when the main menu is enabled again.
 */
void GameManager_UpdateLanguage() {
    GameManager_MenuInitButtons(true);
    GameManager_DrawUnitDescription(GameManager_UnitUnderMouseCursor.Get());
    MessageManager_UpdateMessageBox();

    if (GameManager_PopupButtons.popup_count) {
        GameManager_DeinitPopupButtons(false);
        GameManager_InitPopupButtons(GameManager_SelectedUnit.Get());
    }

    GameManager_UpdateDrawBounds();
    win_draw(WindowManager_GetWindow(WINDOW_MAIN_WINDOW)->id);
}

void GameManager_MenuClickPreferencesButton() {
    const std::string language = ResourceManager_GetLanguages().GetLanguage();

    GameManager_SetPanelButtonState(MENU_GUI_ITEM_PREFS_BUTTON, false);

    GameManager_DisableMainMenu();

    ResourceManager_GetSettings()->SetNumericValue("enemy_halt",
                                                   UnitsManager_TeamInfo[GameManager_PlayerTeam].enemy_halt);

    menu_preferences_window(GameManager_PlayerTeam);

    const bool enemy_halt = ResourceManager_GetSettings()->GetNumericValue("enemy_halt") != 0;

    if (UnitsManager_TeamInfo[GameManager_PlayerTeam].enemy_halt != enemy_halt) {
        UnitsManager_TeamInfo[GameManager_PlayerTeam].enemy_halt = enemy_halt;

        if (Remote_IsNetworkGame) {
            Remote_SendNetPacket_09(GameManager_PlayerTeam);
        }
    }

    GameManager_RealTime = ResourceManager_GetSettings()->GetNumericValue("real_time");
    GameManager_FastMovement = ResourceManager_GetSettings()->GetNumericValue("fast_movement");
    GameManager_QuickScroll =
        (ResourceManager_GetSettings()->GetNumericValue("quick_scroll") * Gfx_MapScalingFactor) / GFX_SCALE_DENOMINATOR;

    if (Remote_IsNetworkGame) {
        GameManager_PlayMode = ResourceManager_GetSettings()->GetNumericValue("play_mode");

        Remote_SendNetPacket_17();
    }

    if (GameManager_AllVisible != ResourceManager_GetSettings()->GetNumericValue("all_visible")) {
        Access_UpdateVisibilityStatus(ResourceManager_GetSettings()->GetNumericValue("all_visible"));
    }

    for (int32_t team = PLAYER_TEAM_RED; team < PLAYER_TEAM_MAX - 1; ++team) {
        UnitsManager_TeamInfo[team].team_type =
            ResourceManager_GetSettings()->GetNumericValue(menu_team_player_setting[team]);
    }

    if (language != ResourceManager_GetLanguages().GetLanguage()) {
        GameManager_UpdateLanguage();
    }

    GameManager_EnableMainMenu(&*GameManager_SelectedUnit);
}

void GameManager_MenuClickFileButton(bool is_saving_allowed) {
    if (QuickBuild_MenuActive) {
        UnitsManager_DestroyUnit(&*QuickBuild_PreviewUnit, false);
        QuickBuild_MenuActive = false;
    }

    GameManager_DeinitPopupButtons(false);
    GameManager_ManagePlayerAction();

    GameManager_SetPanelButtonState(MENU_GUI_ITEM_FILES_BUTTON, false);

    auto palette_buffer = GameManager_MenuFadeOut();

    Cursor_SetCursor(CURSOR_HAND);

    const auto mission_category = ResourceManager_GetMissionManager()->GetMission()->GetCategory();

    auto save_slot = SaveLoadMenu_MenuLoop(mission_category, is_saving_allowed);

    GameManager_LoadGame(save_slot, palette_buffer);
}

void GameManager_MenuClickGridButton(bool rest_state) {
    GameManager_DisplayButtonGrid = rest_state;
    GameManager_SetPanelButtonState(MENU_GUI_ITEM_GRID_BUTTON, rest_state);
    GameManager_UpdateDrawBounds();
}

void GameManager_MenuClickEndTurnButton(bool rest_state) {
    Button* const button = GameManager_MenuItems[MENU_GUI_ITEM_ENDTURN_BUTTON].button;
    const int32_t color = (GameManager_ActiveTurnTeam == PLAYER_TEAM_GRAY) ? 0xFF : GameManager_ActiveTurnTeam + 1;
    const int32_t font = Text_GetFont();
    const Rect bounds = button->GetBounds();
    WindowInfo window;

    button->CopyDown(static_cast<ResourceID>(GameManager_ActiveTurnTeam + R_ENDT_D));

    /* The caption goes on a copy, as the picture itself serves every language. */
    button->Allocate();

    window.buffer = button->GetDownData();
    window.width = bounds.lrx - bounds.ulx;

    Text_SetFont(GNW_TEXT_FONT_5);
    Text_TextBox(&window, _(aeb0), 0, 0, window.width, bounds.lry - bounds.uly, true, true,
                 FontColor(color, color, 0x3F));
    Text_SetFont(font);

    button->Disable();
    button->Enable();
    button->SetRestState(!rest_state);
}

void GameManager_MenuClickSurveyButton(bool rest_state) {
    GameManager_DisplayButtonSurvey = rest_state;
    GameManager_SetPanelButtonState(MENU_GUI_ITEM_SURVEY_BUTTON, rest_state);
    GameManager_UpdateDrawBounds();
}

void GameManager_FlicButtonRFunction(ButtonID bid, intptr_t value) {
    if (!GameManager_TextEditUnitName && GameManager_SelectedUnit != nullptr &&
        GameManager_SelectedUnit->team == GameManager_PlayerTeam &&
        UnitsManager_TeamInfo[GameManager_PlayerTeam].team_type == TEAM_TYPE_PLAYER) {
        WindowInfo* window;
        Rect bounds;
        const std::string display_name = GameManager_SelectedUnit->GetDisplayName();

        window = WindowManager_GetWindow(WINDOW_CORNER_FLIC);
        GameManager_UnitName = GameManager_SelectedUnit->GetName();

        Text_SetFont(GNW_TEXT_FONT_2);

        bounds.ulx = Text_GetWidth(display_name.c_str()) - Text_GetWidth(GameManager_UnitName.c_str());
        bounds.uly = 0;
        bounds.lrx = window->window.lrx - window->window.ulx;
        bounds.lry = Text_GetHeight();

        GameManager_MenuDisplayControls[MENU_DISPLAY_CONTROL_CORNER_FLIC].image->Write(window, &bounds);
        GameManager_TextEditUnitName =
            new (std::nothrow) TextEdit(window, GameManager_UnitName, TextEdit::NameLimit, bounds.ulx, 0,
                                        bounds.lrx - bounds.ulx, Text_GetHeight(), 2, GNW_TEXT_FONT_2);

        GameManager_TextEditUnitName->LoadBgImage();

        Text_Blit(&window->buffer[bounds.ulx], GameManager_UnitName.c_str(), bounds.lrx - bounds.ulx, window->width,
                  COLOR_GREEN);

        GameManager_TextEditUnitName->EnterTextEditField();

        bounds.ulx += window->window.ulx;
        bounds.uly += window->window.uly;
        bounds.lrx += window->window.ulx;
        bounds.lry += window->window.uly;

        win_draw_rect(window->id, &bounds);
    }
}

void GameManager_SaveLoadGame(bool save_load_mode) {
    if (SaveLoadMenu_SaveSlot == -1) {
        SaveLoadMenu_SaveSlot = 10;
    }

    if (SaveLoadMenu_SaveSlot != -1) {
        SaveFileInfo save_file_info;

        const auto mission_category = ResourceManager_GetMissionManager().get()->GetMission()->GetCategory();
        const auto save_file_category = SaveLoad_GetSaveFileCategory(mission_category);

        const auto file_name = SaveLoad_GetSaveFileName(save_file_category, SaveLoadMenu_SaveSlot);

        if (SaveLoad_GetSaveFileInfo(save_file_category, SaveLoadMenu_SaveSlot, save_file_info)) {
            const std::string question = Text_Format(Message(save_load_mode ? 0xe285 : 0x470e)
                                                         .AddText("file", file_name)
                                                         .AddText("name", save_file_info.save_name));

            if (OKCancelMenu_Menu(question.c_str())) {
                if (save_load_mode) {
                    if (Remote_IsNetworkGame) {
                        Remote_SendNetPacket_16(file_name, save_file_info.save_name);
                    }

                    SaveLoadMenu_Save(file_name, save_file_info.save_name, true);
                    MessageManager_DrawMessage(Message(0xf640), MESSAGE_BOX_NOTICE, MESSAGE_BOX_MODELESS);

                } else if (SaveLoad_LoadSlotMission(save_file_category, SaveLoadMenu_SaveSlot)) {
                    GameManager_LoadGame(SaveLoadMenu_SaveSlot, GameManager_MenuFadeOut());
                }
            }

        } else {
            // Save file doesn't exist in this slot, open the menu instead
            GameManager_MenuClickFileButton(save_load_mode);
        }

    } else {
        GameManager_MenuClickFileButton(save_load_mode);
    }
}

void GameManager_MenuInitDisplayControls() {
    WindowInfo* window;
    int32_t width;
    int32_t height;

    window = WindowManager_GetWindow(WINDOW_CORNER_FLIC);

    Gamemanager_FlicButton =
        new (std::nothrow) Button(window->window.ulx, window->window.uly, window->window.lrx - window->window.ulx, 14);
    Gamemanager_FlicButton->SetRFunc(GameManager_FlicButtonRFunction,
                                     reinterpret_cast<intptr_t>(Gamemanager_FlicButton));
    Gamemanager_FlicButton->RegisterButton(window->id);
    GameManager_MenuInitButtons(true);

    for (auto& control : GameManager_MenuDisplayControls) {
        window = WindowManager_GetWindow(control.window_id);
        width = window->window.lrx - window->window.ulx + 1;
        height = window->window.lry - window->window.uly + 1;
        control.image = new (std::nothrow) Image(0, 0, width, height);
        control.image->Copy(window);

        if (control.resource_id == INVALID_ID) {
            control.button = nullptr;
        } else {
            control.button = new (std::nothrow)
                Button(control.resource_id, control.resource_id, window->window.ulx, window->window.uly);
            control.button->SetFlags(0x20);
            control.button->RegisterButton(window->id);
            control.button->Enable();
        }
    }

    GameManager_DisplayControlsInitialized = true;
}

void GameManager_DrawMouseCoordinates(int32_t x, int32_t y) {
    GameManager_DrawDisplayPanel(MENU_DISPLAY_CONTROL_COORDINATES, std::format("{:03}-{:03}", x, y).c_str(), 0xA2, 21);
}

bool GameManager_HandleProximityOverlaps() {
    bool flag;

    do {
        flag = false;

        for (int32_t team = PLAYER_TEAM_MAX - 1; team >= PLAYER_TEAM_RED; --team) {
            if (UnitsManager_TeamInfo[team].team_type == TEAM_TYPE_PLAYER &&
                (UnitsManager_TeamMissionSupplies[team].proximity_alert_ack == 2 ||
                 UnitsManager_TeamMissionSupplies[team].proximity_alert_ack == 3)) {
                flag = true;

                GameManager_PlayerTeam = team;
                GameManager_ActiveTurnTeam = team;

                GameManager_UpdateMainMapView(MAP_VIEW_ZOOM, 4, 0, false);
                GameManager_ProcessTick(true);
                GameManager_DrawSelectSiteMessage(team);

                if (!GameManager_SelectSite(team)) {
                    return false;
                }
            }
        }
    } while (flag);

    return true;
}

void GameManager_SetUnitOrder(const UnitOrderType order, const UnitOrderStateType state, UnitInfo* unit, int32_t grid_x,
                              int32_t grid_y, const UnitInfo::OrderContext& context) {
    UnitInfo::OrderContext order_context = context;

    GameManager_DeinitPopupButtons(false);

    if (order == ORDER_MOVE_TO_ATTACK) {
        UnitInfo* target = Access_GetAttackTarget(unit, grid_x, grid_y);

        if (target) {
            order_context.enemy = target;

        } else {
            if (unit->shots > 0) {
                UnitsManager_SetNewOrder(unit, ORDER_REQUEST_COMMAND, ORDER_FIRE, ORDER_STATE_INIT,
                                         {.fire_on = Point(grid_x, grid_y)});
            }

            return;
        }
    }

    order_context.move_to = Point(grid_x, grid_y);

    // a unit that does not take the order keeps its group, its survey and its tasks
    if (OrderGate_AdmitRequest(unit, ORDER_REQUEST_COMMAND, order, state)) {
        if (order == ORDER_MOVE_TO_UNIT) {
            unit->ClearUnitList();
        }

        unit->auto_survey = false;
        unit->RemoveTasks();
        UnitsManager_SetNewOrder(unit, ORDER_REQUEST_COMMAND, order, state, order_context);
    }

    if (GameManager_SelectedUnit == unit) {
        GameManager_UpdateInfoDisplay(&*GameManager_SelectedUnit);
    }
}

bool GameManager_IsValidStartingPosition(int32_t grid_x, int32_t grid_y) {
    Point point;

    if (grid_x < 1 || grid_y < 1 || (grid_x + 3) > ResourceManager_MapSize.x ||
        (grid_y + 3) > ResourceManager_MapSize.y) {
        return false;
    }

    for (point.x = grid_x - 1; point.x < grid_x + 3; ++point.x) {
        for (point.y = grid_y - 1; point.y < grid_y + 3; ++point.y) {
            if (Access_GetModifiedSurfaceType(point.x, point.y) != SURFACE_TYPE_LAND) {
                return false;
            }
        }
    }

    return true;
}

uint8_t GameManager_GetWindowCursor(int32_t grid_x, int32_t grid_y) {
    UnitInfo* team_unit =
        Access_GetCellTeamUnit(GameManager_SelectedUnit.Get(), grid_x, grid_y, GameManager_PlayerTeam);
    UnitInfo* unit_under_cursor = team_unit;

    if (!unit_under_cursor) {
        unit_under_cursor = Access_GetEnemyUnit(GameManager_PlayerTeam, grid_x, grid_y, SELECTABLE);
    }

    if (GameManager_UnitUnderMouseCursor != unit_under_cursor) {
        GameManager_DrawUnitDescription(unit_under_cursor);

        GameManager_UnitUnderMouseCursor = unit_under_cursor;
    }

    GameManager_MousePosition.x = grid_x;
    GameManager_MousePosition.y = grid_y;

    if (GameManager_MousePosition.x >= ResourceManager_MapSize.x ||
        GameManager_MousePosition.y >= ResourceManager_MapSize.y) {
        return CURSOR_HAND;
    }

    if (!GameManager_IsPlayerTurn()) {
        uint8_t result;

        if (team_unit) {
            result = CURSOR_FRIEND;

        } else {
            result = CURSOR_UNIT_NO_GO;
        }

        return result;
    }

    if (QuickBuild_MenuActive) {
        return CURSOR_HAND;
    }

    if (GameManager_GameState == GAME_STATE_7_SITE_SELECT) {
        uint8_t result;

        if (GameManager_IsValidStartingPosition(grid_x, grid_y)) {
            result = CURSOR_UNIT_GO;

        } else if (GameManager_MousePosition.x >= ResourceManager_MapSize.x ||
                   GameManager_MousePosition.y >= ResourceManager_MapSize.y) {
            result = CURSOR_HAND;

        } else {
            result = CURSOR_UNIT_NO_GO;
        }

        return result;
    }

    if (GameManager_RenderState != 0) {
        if (GameManager_MousePosition2.x != GameManager_MouseX || GameManager_MousePosition2.y != GameManager_MouseY) {
            if (GameManager_RenderState == 1) {
                if ((labs(GameManager_MousePosition2.x - GameManager_MouseX) > 16) ||
                    (labs(GameManager_MousePosition2.y - GameManager_MouseY) > 16)) {
                    GameManager_RenderState = 2;
                }
            }

            if (GameManager_RenderState == 2) {
                GameManager_MousePosition2.x = GameManager_MouseX;
                GameManager_MousePosition2.y = GameManager_MouseY;

                GameManager_RenderEnable = true;
                GameManager_RenderFlag1 = true;

                GameManager_ManagePlayerAction();
            }
        }

        if (GameManager_RenderState == 2) {
            return CURSOR_HAND;
        }
    }

    if (GameManager_SelectedUnit == nullptr ||
        !OrderGate_Admit(&*GameManager_SelectedUnit, ORDER_ISSUER_PLAYER, GameManager_PlayerTeam)) {
        uint8_t result;

        if (GameManager_SelectedUnit != nullptr && GameManager_SelectedUnit == team_unit &&
            !GameManager_SelectedUnit->IsDisabled()) {
            result = CURSOR_UNIT_NO_GO;

        } else if (GameManager_SelectedUnit != nullptr && team_unit && GameManager_SelectedUnit->GetUnitList() &&
                   GameManager_SelectedUnit->GetUnitList() == team_unit->GetUnitList()) {
            result = CURSOR_UNIT_NO_GO;

        } else if (team_unit && !(team_unit->flags & GROUND_COVER)) {
            result = CURSOR_FRIEND;

        } else {
            result = CURSOR_UNIT_NO_GO;
        }

        return result;
    }

    if (Access_IsGroupOrderInterrupted(&*GameManager_SelectedUnit)) {
        uint8_t result;

        if (team_unit && team_unit->GetUnitList() == GameManager_SelectedUnit->GetUnitList()) {
            result = CURSOR_UNIT_NO_GO;

        } else if (team_unit && !(team_unit->flags & GROUND_COVER)) {
            result = CURSOR_FRIEND;

        } else {
            result = CURSOR_UNIT_NO_GO;
        }

        return result;
    }

    if ((GameManager_SelectedUnit->GetOrder() == ORDER_BUILD ||
         GameManager_SelectedUnit->GetOrder() == ORDER_AWAIT_TAPE_POSITIONING) &&
        (GameManager_SelectedUnit->flags & MOBILE_LAND_UNIT)) {
        return GameManager_GetBuilderUnitCursor(&*GameManager_SelectedUnit, grid_x, grid_y, team_unit);
    }

    if (GameManager_SelectedUnit->GetOrder() == ORDER_IDLE) {
        return GameManager_GetAirUnitCursor(&*GameManager_SelectedUnit, grid_x, grid_y, team_unit);
    }

    if (GameManager_SelectedUnit->GetOrderState() == ORDER_STATE_EXECUTING_ORDER) {
        UnitInfo* enemy;

        enemy = Access_GetEnemyUnit(GameManager_PlayerTeam, grid_x, grid_y, SELECTABLE);

        if (enemy && enemy->GetUnitType() != CNCT_4W &&
            (!(enemy->flags & GROUND_COVER) || enemy->GetUnitType() == LANDMINE || enemy->GetUnitType() == SEAMINE) &&
            Access_IsValidAttackTarget(GameManager_SelectedUnit.Get(), enemy)) {
            uint8_t result;

            result = GameManager_GetMilitaryCursor(enemy, grid_x, grid_y);

            if (result != CURSOR_UNIT_NO_GO || !team_unit) {
                return result;
            }
        }
    }

    if (GameManager_SelectedUnit->targeting_mode) {
        uint8_t result;

        if (GameManager_SelectedUnit == team_unit) {
            result = CURSOR_FRIEND;

        } else if (GameManager_SelectedUnit->shots == 0) {
            result = CURSOR_UNIT_NO_GO;

        } else if (!Access_IsWithinAttackRange(&*GameManager_SelectedUnit, grid_x, grid_y,
                                               GameManager_SelectedUnit->GetBaseValues()->GetAttribute(ATTRIB_RANGE))) {
            result = CURSOR_UNIT_NO_GO;

        } else if (team_unit &&
                   !Access_IsValidAttackTarget(&*GameManager_SelectedUnit, team_unit, Point(grid_x, grid_y))) {
            result = CURSOR_UNIT_NO_GO;

        } else {
            unit_under_cursor = team_unit;

            if (!unit_under_cursor) {
                unit_under_cursor = Access_GetEnemyUnit(GameManager_PlayerTeam, grid_x, grid_y, SELECTABLE);
            }

            Cursor_DrawAttackPowerCursor(&*GameManager_SelectedUnit, unit_under_cursor, CURSOR_ENEMY);

            result = CURSOR_ENEMY;
        }

        return result;
    }

    if (GameManager_SelectedUnit->enter_mode) {
        uint8_t result;

        if (GameManager_SelectedUnit == team_unit) {
            result = CURSOR_FRIEND;

        } else {
            if (Access_GetReceiverUnit(&*GameManager_SelectedUnit, grid_x, grid_y)) {
                result = CURSOR_UNIT_GO;

            } else {
                result = CURSOR_UNIT_NO_GO;
            }
        }

        return result;
    }

    {
        uint32_t flags;
        uint8_t result;

        flags = GameManager_SelectedUnit->flags & (MOBILE_AIR_UNIT | MOBILE_SEA_UNIT | MOBILE_LAND_UNIT | STATIONARY);

        switch (flags) {
            case MOBILE_AIR_UNIT: {
                if (GameManager_SelectedUnit->cursor == CURSOR_ARROW_SW &&
                    GameManager_SelectedUnit->GetOrderState() == ORDER_STATE_EXECUTING_ORDER) {
                    if (GameManager_SelectedUnit->storage <
                        GameManager_SelectedUnit->GetBaseValues()->GetAttribute(ATTRIB_STORAGE)) {
                        GameManager_Unit = Access_GetTeamUnit(grid_x, grid_y, GameManager_PlayerTeam, MOBILE_LAND_UNIT);

                        if (GameManager_Unit &&
                            UnitsManager_IsWaitingPassenger(&*GameManager_SelectedUnit, GameManager_Unit) &&
                            !Access_GetTeamUnit(grid_x, grid_y, GameManager_PlayerTeam, MOBILE_AIR_UNIT)) {
                            return CURSOR_LOAD;
                        }
                    }
                }

                if (team_unit && team_unit->GetUnitType() != LANDPAD && !(team_unit->flags & GROUND_COVER)) {
                    result = CURSOR_FRIEND;

                } else if (GameManager_IsShiftKeyPressed) {
                    result = CURSOR_WAY;

                } else {
                    result = CURSOR_UNIT_GO;
                }
            } break;

            case MOBILE_LAND_UNIT:
            case MOBILE_SEA_UNIT:
            case (MOBILE_SEA_UNIT | MOBILE_LAND_UNIT): {
                result = GameManager_GetUnitActionCursor(&*GameManager_SelectedUnit, grid_x, grid_y, team_unit);
            } break;

            case STATIONARY: {
                if (GameManager_SelectedUnit->cursor == CURSOR_ARROW_SW) {
                    if (GameManager_SelectedUnit->storage <
                        GameManager_SelectedUnit->GetBaseValues()->GetAttribute(ATTRIB_STORAGE)) {
                        switch (GameManager_SelectedUnit->GetUnitType()) {
                            case DEPOT: {
                                GameManager_Unit =
                                    Access_GetTeamUnit(grid_x, grid_y, GameManager_PlayerTeam, MOBILE_LAND_UNIT);

                                if (GameManager_Unit &&
                                    UnitsManager_IsWaitingPassenger(&*GameManager_SelectedUnit, GameManager_Unit) &&
                                    GameManager_Unit->GetUnitType() != COMMANDO &&
                                    GameManager_Unit->GetUnitType() != INFANTRY) {
                                    return CURSOR_LOAD;
                                }
                            } break;

                            case HANGAR: {
                                GameManager_Unit =
                                    Access_GetTeamUnit(grid_x, grid_y, GameManager_PlayerTeam, MOBILE_AIR_UNIT);

                                if (GameManager_Unit &&
                                    UnitsManager_IsWaitingPassenger(&*GameManager_SelectedUnit, GameManager_Unit)) {
                                    return CURSOR_LOAD;
                                }
                            } break;

                            case DOCK: {
                                GameManager_Unit =
                                    Access_GetTeamUnit(grid_x, grid_y, GameManager_PlayerTeam, MOBILE_SEA_UNIT);

                                if (GameManager_Unit && !(GameManager_Unit->flags & MOBILE_LAND_UNIT) &&
                                    UnitsManager_IsWaitingPassenger(&*GameManager_SelectedUnit, GameManager_Unit)) {
                                    return CURSOR_LOAD;
                                }
                            } break;

                            case BARRACKS: {
                                GameManager_Unit =
                                    Access_GetTeamUnit(grid_x, grid_y, GameManager_PlayerTeam, MOBILE_LAND_UNIT);

                                if (GameManager_Unit &&
                                    UnitsManager_IsWaitingPassenger(&*GameManager_SelectedUnit, GameManager_Unit) &&
                                    (GameManager_Unit->GetUnitType() == COMMANDO ||
                                     GameManager_Unit->GetUnitType() == INFANTRY)) {
                                    return CURSOR_LOAD;
                                }
                            } break;
                        }
                    }
                }

                if (GameManager_SelectedUnit->cursor != CURSOR_HIDDEN) {
                    GameManager_Unit = Access_GetUnit2(grid_x, grid_y, GameManager_PlayerTeam);

                    if (GameManager_Unit &&
                        GameManager_IsValidTransferTarget(GameManager_Unit, &*GameManager_SelectedUnit)) {
                        switch (GameManager_SelectedUnit->cursor) {
                            case CURSOR_ARROW_NE: {
                                if (UnitsManager_IsOfferedPartner(&*GameManager_SelectedUnit, GameManager_Unit,
                                                                  ORDER_TRANSFER)) {
                                    return CURSOR_TRANSFER;
                                }
                            } break;

                            case CURSOR_ARROW_S: {
                                if (UnitsManager_IsOfferedPartner(&*GameManager_SelectedUnit, GameManager_Unit,
                                                                  ORDER_RELOAD)) {
                                    return CURSOR_RELOAD;
                                }
                            } break;
                        }
                    }
                }

                if (team_unit) {
                    return CURSOR_FRIEND;
                } else {
                    return CURSOR_UNIT_NO_GO;
                }
            } break;

            default: {
                result = CURSOR_UNIT_NO_GO;
            } break;
        }

        return result;
    }
}

void GameManager_PathBuild(UnitInfo* unit) {
    SDL_assert(GameManager_TempTape != nullptr);

    ResourceManager_GetSoundManager().PlayVoice(V_M049, V_F050, -1);

    unit->move_to_grid_x = GameManager_TempTape->grid_x;
    unit->move_to_grid_y = GameManager_TempTape->grid_y;

    UnitsManager_DestroyUnit(&*GameManager_TempTape, false);
    GameManager_TempTape = nullptr;

    unit->path = nullptr;

    if (Remote_IsNetworkGame) {
        Remote_SendNetPacket_38(unit);
    }

    if (unit->GetUnitType() == ENGINEER &&
        (unit->grid_x != unit->move_to_grid_x || unit->grid_y != unit->move_to_grid_y)) {
        unit->path = new (std::nothrow) GroundPath(unit->move_to_grid_x, unit->move_to_grid_y);

        unit->path->AppendLinearSteps(unit->move_to_grid_x - unit->grid_x, unit->move_to_grid_y - unit->grid_y);

        if (Remote_IsNetworkGame) {
            Remote_SendNetPacket_38(unit);
        }

        GameManager_UpdateDrawBounds();
    }

    UnitsManager_StartBuild(unit);
    GameManager_AutoSelectNext(unit);
}

void GameManager_ReloadUnit(UnitInfo* unit1, UnitInfo* unit2) {
    if (unit2->IsDisabled()) {
        ResourceManager_GetSoundManager().PlaySfx(NCANC0);
        MessageManager_DrawMessage(Message(0xd984), MESSAGE_BOX_NOTICE, MESSAGE_BOX_MODELESS);

    } else if (!UnitsManager_IsValidPartner(unit1, unit2, ORDER_RELOAD)) {
        ResourceManager_GetSoundManager().PlaySfx(NCANC0);

    } else if (unit1->storage) {
        if (UnitsManager_SetNewOrder(unit1, ORDER_REQUEST_COMMAND, ORDER_RELOAD, ORDER_STATE_INIT, {.parent = unit2})) {
            MessageManager_DrawMessage(Message(0x1fd7), MESSAGE_BOX_INFO, MESSAGE_BOX_MODELESS);
            ResourceManager_GetSoundManager().PlayVoice(V_M085, V_F085);
        }

    } else {
        ResourceManager_GetSoundManager().PlaySfx(NCANC0);
        MessageManager_DrawMessage(Message(0x930a), MESSAGE_BOX_NOTICE, MESSAGE_BOX_MODELESS);
    }
}

void GameManager_RepairUnit(UnitInfo* unit1, UnitInfo* unit2) {
    if (unit2->IsDisabled()) {
        ResourceManager_GetSoundManager().PlaySfx(NCANC0);
        MessageManager_DrawMessage(Message(0x7c90), MESSAGE_BOX_NOTICE, MESSAGE_BOX_MODELESS);

    } else if (!UnitsManager_IsValidPartner(unit1, unit2, ORDER_REPAIR)) {
        ResourceManager_GetSoundManager().PlaySfx(NCANC0);

    } else if (unit1->storage) {
        if (UnitsManager_SetNewOrder(unit1, ORDER_REQUEST_COMMAND, ORDER_REPAIR, ORDER_STATE_INIT, {.parent = unit2})) {
            MessageManager_DrawMessage(Message(0x5ae3), MESSAGE_BOX_INFO, MESSAGE_BOX_MODELESS);
            ResourceManager_GetSoundManager().PlayVoice(V_M210, V_F210);
        }

    } else {
        ResourceManager_GetSoundManager().PlaySfx(NCANC0);
        MessageManager_DrawMessage(Message(0xc65e), MESSAGE_BOX_NOTICE, MESSAGE_BOX_MODELESS);
    }
}

void GameManager_TransferCargo(UnitInfo* unit1, UnitInfo* unit2) {
    UnitInfo* const partner = GameManager_GetTransferPartner(unit1, unit2);

    if (unit2->IsDisabled()) {
        ResourceManager_GetSoundManager().PlaySfx(NCANC0);
        MessageManager_DrawMessage(Message(0x42b7), MESSAGE_BOX_NOTICE, MESSAGE_BOX_MODELESS);

    } else if (partner == nullptr) {
        ResourceManager_GetSoundManager().PlaySfx(NCANC0);

    } else {
        int32_t cargo_transferred;

        cargo_transferred = TransferMenu_Menu(unit1, partner);

        // the amount goes with a transfer that the unit takes
        if (cargo_transferred &&
            OrderGate_AdmitRequest(unit1, ORDER_REQUEST_COMMAND, ORDER_TRANSFER, ORDER_STATE_INIT)) {
            uint32_t message_key{0};

            unit1->transfer_cargo = cargo_transferred;

            UnitsManager_SetNewOrder(unit1, ORDER_REQUEST_COMMAND, ORDER_TRANSFER, ORDER_STATE_INIT,
                                     {.parent = partner});

            cargo_transferred = labs(cargo_transferred);

            switch (ResourceManager_GetUnit(unit1->GetUnitType()).GetCargoType()) {
                case Unit::CargoType::CARGO_TYPE_RAW: {
                    message_key = 0xea89;
                } break;

                case Unit::CargoType::CARGO_TYPE_FUEL: {
                    message_key = 0x311d;
                } break;

                case Unit::CargoType::CARGO_TYPE_GOLD: {
                    message_key = 0x9880;
                } break;
            }

            MessageManager_DrawMessage(Message(message_key).AddInteger("amount", cargo_transferred), MESSAGE_BOX_INFO,
                                       MESSAGE_BOX_MODELESS);

            ResourceManager_GetSoundManager().PlayVoice(V_M224, V_F224);
        }
    }
}

void GameManager_StealUnit(UnitInfo* unit1, UnitInfo* unit2) {
    unit2 = Access_GetAttackTarget(unit1, unit2->grid_x, unit2->grid_y);

    if (unit2) {
        if (unit1->shots == 0) {
            MessageManager_DrawMessage(Message(0xf37a), MESSAGE_BOX_INFO, MESSAGE_BOX_MODELESS);

        } else if (OrderGate_AdmitRequest(unit1, ORDER_REQUEST_COMMAND, ORDER_AWAIT_STEAL_UNIT, ORDER_STATE_INIT)) {
            // the dice are rolled for a steal that the unit takes
            unit1->stealth_dice_roll = Randomizer_Generate(101);

            UnitsManager_SetNewOrder(unit1, ORDER_REQUEST_COMMAND, ORDER_AWAIT_STEAL_UNIT, ORDER_STATE_INIT,
                                     {.parent = unit2});
        }
    }
}

void GameManager_DisableUnit(UnitInfo* unit1, UnitInfo* unit2) {
    unit2 = Access_GetAttackTarget(unit1, unit2->grid_x, unit2->grid_y);

    if (unit2) {
        if (unit1->shots == 0) {
            MessageManager_DrawMessage(Message(0x3e56), MESSAGE_BOX_INFO, MESSAGE_BOX_MODELESS);

        } else if (OrderGate_AdmitRequest(unit1, ORDER_REQUEST_COMMAND, ORDER_AWAIT_DISABLE_UNIT, ORDER_STATE_INIT)) {
            // the dice are rolled for a disable that the unit takes
            unit1->stealth_dice_roll = Randomizer_Generate(101);

            UnitsManager_SetNewOrder(unit1, ORDER_REQUEST_COMMAND, ORDER_AWAIT_DISABLE_UNIT, ORDER_STATE_INIT,
                                     {.parent = unit2});
        }
    }
}

void GameManager_FindValidStartingPosition(Point* position) {
    if (!GameManager_IsValidStartingPosition(position->x, position->y)) {
        for (int32_t range = 2;; range += 2) {
            --position->x;
            ++position->y;

            for (int32_t direction = 0; direction < 8; direction += 2) {
                for (int32_t i = 0; i < range; ++i) {
                    *position += DIRECTION_OFFSETS[direction];
                    if (GameManager_IsValidStartingPosition(position->x, position->y)) {
                        return;
                    }
                }
            }
        }
    }
}

void GameManager_PopulateMapWithResources() {
    ResourceAllocator allocator_materials(CARGO_MATERIALS);
    ResourceAllocator allocator_fuel(CARGO_FUEL);
    ResourceAllocator allocator_gold(CARGO_GOLD);

    const int32_t max_resources{ResourceManager_GetSettings()->GetNumericValue("max_resources")};
    const int32_t minimum_fuel{(max_resources * 8 + 10) / 20};
    const int32_t minimum_materials{(max_resources * 12 + 10) / 20};

    Randomizer_SetSeed(Remote_RngSeed);

    allocator_materials.PopulateCargoMap();
    allocator_fuel.PopulateCargoMap();
    allocator_gold.PopulateCargoMap();

    for (int32_t team = PLAYER_TEAM_RED; team < PLAYER_TEAM_MAX - 1; ++team) {
        if (UnitsManager_TeamInfo[team].team_type != TEAM_TYPE_NONE) {
            GameManager_FindValidStartingPosition(&UnitsManager_TeamMissionSupplies[team].starting_position);
            allocator_materials.Optimize(UnitsManager_TeamMissionSupplies[team].starting_position, minimum_materials,
                                         100);
            allocator_fuel.Optimize(UnitsManager_TeamMissionSupplies[team].starting_position, minimum_fuel, 100);
        }
    }

    allocator_materials.SeparateResources(&allocator_fuel);

    allocator_materials.ConcentrateResources();
    allocator_fuel.ConcentrateResources();
    allocator_gold.ConcentrateResources();

    ResourceAllocator::SettleMinimumResourceLevels(ResourceManager_GetSettings()->GetNumericValue("min_resources"));
}

/* Moves the point to the nearest place for a group of alien ruins. Returns false if the map has none.
 */
bool GameManager_FindSpot(Point* point) {
    const int32_t farthest_edge = std::max<int32_t>(
        {point->x, ResourceManager_MapSize.x - point->x, point->y, ResourceManager_MapSize.y - point->y});

    for (int32_t range = 2; range <= 2 * farthest_edge; range += 2) {
        --point->x;
        ++point->y;

        for (int32_t direction = 0; direction < 8; direction += 2) {
            for (int32_t i = 0; i < range; ++i) {
                *point += DIRECTION_OFFSETS[direction];

                if (point->x >= 1 && point->y >= 1 && point->x + 3 < ResourceManager_MapSize.x &&
                    point->y + 3 < ResourceManager_MapSize.y) {
                    bool is_found;

                    is_found = true;

                    for (int32_t team = PLAYER_TEAM_RED; team < PLAYER_TEAM_MAX - 1; ++team) {
                        if (UnitsManager_TeamInfo[team].team_type != TEAM_TYPE_NONE) {
                            if (Access_GetSquaredDistance(
                                    UnitsManager_TeamMissionSupplies[team].starting_position.x - point->x,
                                    UnitsManager_TeamMissionSupplies[team].starting_position.y - point->y) < 256) {
                                is_found = false;
                            }
                        }
                    }

                    for (int32_t grid_x = point->x; grid_x < point->x + 2 && is_found; ++grid_x) {
                        for (int32_t grid_y = point->y; grid_y < point->y + 2 && is_found; ++grid_y) {
                            if (Access_GetModifiedSurfaceType(grid_x, grid_y) == SURFACE_TYPE_AIR) {
                                is_found = false;
                            }
                        }
                    }

                    if (is_found) {
                        return true;
                    }
                }
            }
        }
    }

    return false;
}

void GameManager_SpawnAlienDerelicts(Point point, int32_t alien_unit_value) {
    SmartPointer<UnitInfo> unit;
    Rect bounds;
    Point position;
    int32_t surface_type;

    rect_init(&bounds, 0, 0, ResourceManager_MapSize.x, ResourceManager_MapSize.y);

    unit = UnitsManager_DeployUnit(LRGSLAB, PLAYER_TEAM_ALIEN, nullptr, point.x, point.y, 0, false, true);

    unit =
        UnitsManager_DeployUnit(GameManager_AlienBuildings[Randomizer_Generate(std::size(GameManager_AlienBuildings))],
                                PLAYER_TEAM_ALIEN, nullptr, point.x, point.y, 0, false, true);

    position.x = point.x - 1;
    position.y = point.y + 2;

    for (int32_t direction = 0; direction < 8; direction += 2) {
        for (int32_t step_count = 0; step_count < 3; ++step_count) {
            position += DIRECTION_OFFSETS[direction];
            if (Access_IsInsideBounds(&bounds, &position)) {
                surface_type = Access_GetSurfaceType(position.x, position.y);

                if (surface_type == SURFACE_TYPE_WATER || surface_type == SURFACE_TYPE_COAST) {
                    unit = UnitsManager_DeployUnit(BRIDGE, PLAYER_TEAM_ALIEN, nullptr, position.x, position.y, 0, false,
                                                   true);
                }
            }
        }
    }

    {
        ObjectArray<Point> land_tiles;
        ObjectArray<Point> water_tiles;
        int32_t cost;
        int32_t value;
        uint32_t index;

        cost = UnitsManager_GetCurrentUnitValues(&UnitsManager_TeamInfo[PLAYER_TEAM_ALIEN], ALNTANK)
                   ->GetAttribute(ATTRIB_TURNS);

        for (int32_t offset = 2; alien_unit_value >= cost && offset > 0; --offset) {
            land_tiles.Clear();
            water_tiles.Clear();

            position.x = point.x - offset;
            position.y = point.y + offset + 1;

            for (int32_t direction = 0; direction < 8; direction += 2) {
                for (int32_t step_count = 0; step_count < 2 * offset + 1; ++step_count) {
                    position += DIRECTION_OFFSETS[direction];

                    if (Access_IsInsideBounds(&bounds, &position)) {
                        surface_type = Access_GetModifiedSurfaceType(position.x, position.y);

                        if (surface_type == SURFACE_TYPE_WATER) {
                            water_tiles.Append(&position);

                        } else if (surface_type == SURFACE_TYPE_LAND) {
                            land_tiles.Append(&position);
                        }
                    }
                }
            }

            if (alien_unit_value < UnitsManager_GetCurrentUnitValues(&UnitsManager_TeamInfo[PLAYER_TEAM_ALIEN], JUGGRNT)
                                       ->GetAttribute(ATTRIB_TURNS)) {
                value = 1;

            } else {
                value = 0;
            }

            if (alien_unit_value < value) {
                water_tiles.Clear();
            }

            while (alien_unit_value >= cost && (land_tiles.GetCount() + water_tiles.GetCount()) > 0) {
                if ((Randomizer_Generate(land_tiles.GetCount() + water_tiles.GetCount())) + 1 <=
                    water_tiles.GetCount()) {
                    SDL_assert(water_tiles.GetCount() > 0);

                    index = Randomizer_Generate(water_tiles.GetCount());

                    SDL_assert(index < water_tiles.GetCount());

                    position = *water_tiles[index];

                    water_tiles.Remove(index);

                    unit = UnitsManager_DeployUnit(JUGGRNT, PLAYER_TEAM_ALIEN, nullptr, position.x, position.y, 0,
                                                   false, true);

                } else {
                    int32_t alien_unit_index;

                    SDL_assert(land_tiles.GetCount() > 0);

                    index = Randomizer_Generate(land_tiles.GetCount());

                    SDL_assert(index < land_tiles.GetCount());

                    position = *land_tiles[index];

                    land_tiles.Remove(index);

                    do {
                        alien_unit_index = Randomizer_Generate(std::size(GameManager_AlienUnits));
                    } while (UnitsManager_GetCurrentUnitValues(&UnitsManager_TeamInfo[PLAYER_TEAM_ALIEN],
                                                               GameManager_AlienUnits[alien_unit_index])
                                 ->GetAttribute(ATTRIB_TURNS) > alien_unit_value);

                    unit = UnitsManager_DeployUnit(GameManager_AlienUnits[alien_unit_index], PLAYER_TEAM_ALIEN, nullptr,
                                                   position.x, position.y, 0, false, true);
                }

                alien_unit_value -= unit->GetBaseValues()->GetAttribute(ATTRIB_TURNS);

                if (alien_unit_value <
                    UnitsManager_GetCurrentUnitValues(&UnitsManager_TeamInfo[PLAYER_TEAM_ALIEN], JUGGRNT)
                        ->GetAttribute(ATTRIB_TURNS)) {
                    value = 1;

                } else {
                    value = 0;
                }

                if (alien_unit_value < value) {
                    water_tiles.Clear();
                }
            }
        }
    }
}

void GameManager_PopulateMapWithAlienUnits(int32_t alien_seperation, int32_t alien_unit_value) {
    if (alien_unit_value > 0) {
        Point point1;
        Point point2;
        bool flag = false;

        point1.x = Randomizer_Generate((alien_seperation * 4) / 5 + 1);
        point1.y = Randomizer_Generate(alien_seperation / 2 + 1);

        for (int32_t i = point1.x; i < ResourceManager_MapSize.x; i += (alien_seperation * 4) / 5) {
            for (int32_t j = flag ? (alien_seperation / 2 + point1.y) : point1.y; j < ResourceManager_MapSize.y;
                 j += alien_seperation) {
                point2.x = Randomizer_Generate(((alien_seperation / 5) - ((-alien_seperation) / 5)) + 1) +
                           ((-alien_seperation) / 5) + i;
                point2.y = Randomizer_Generate(((alien_seperation / 5) - ((-alien_seperation) / 5)) + 1) +
                           ((-alien_seperation) / 5) + j;

                if (GameManager_FindSpot(&point2)) {
                    GameManager_SpawnAlienDerelicts(point2, alien_unit_value);
                }
            }

            flag = !flag;
        }
    }
}

/* What a team has paid for one of its start units and the cargo of it. The mission loadout and its own cargo are free.
 */
int32_t GameManager_GetStartUnitPrice(uint16_t team, uint32_t index) {
    TeamMissionSupplies* supplies = &UnitsManager_TeamMissionSupplies[team];
    int32_t cargo = *supplies->cargos[index];
    int32_t result;

    if (index < supplies->unit_count) {
        cargo = std::max(cargo - supplies->loadout_cargos[index], 0);
        result = 0;

    } else {
        result = Ai_GetNormalRateBuildCost(*supplies->units[index], team);
    }

    return result + cargo / 5;
}

void GameManager_ProcessTeamMissionSupplyUnits(uint16_t team) {
    TeamMissionSupplies* supplies = &UnitsManager_TeamMissionSupplies[team];
    TeamUnits* team_units = UnitsManager_TeamInfo[team].team_units;
    SmartObjectArray<ResourceID> units(supplies->units);
    SmartObjectArray<uint16_t> cargos(supplies->cargos);
    const int32_t range = std::max(ResourceManager_MapSize.x, ResourceManager_MapSize.y);
    SmartPointer<UnitInfo> mining_station;
    SmartPointer<UnitInfo> power_generator;
    SmartPointer<UnitInfo> team_unit;
    UnitInfo unit;
    Point mining_station_location;
    Point power_generator_location;
    ResourceID unit_type;
    int16_t grid_x;
    int16_t grid_y;

    GameManager_GameState = GAME_STATE_12_DEPLOYING_UNITS;

    team_units->SetGold(supplies->team_gold);

    mining_station_location = GameManager_GetStartPositionMiningStation(team);

    mining_station =
        UnitsManager_DeployUnit(MININGST, team, nullptr, mining_station_location.x, mining_station_location.y, 0);

    mining_station->storage = 0;

    ++UnitsManager_TeamInfo[team].stats_mines_built;
    ++UnitsManager_TeamInfo[team].stats_buildings_built;

    UnitsManager_DeployUnit(LRGSLAB, team, nullptr, mining_station_location.x, mining_station_location.y,
                            Randomizer_Generate(ResourceManager_GetUnit(LRGSLAB).GetFrameInfo().image_count));

    UnitsManager_SetInitialMining(&*mining_station, mining_station_location.x, mining_station_location.y);

    power_generator_location = GameManager_GetStartingPositionPowerGenerator(mining_station_location, team);

    power_generator = UnitsManager_DeployUnit(POWGEN, team, mining_station->GetComplex(), power_generator_location.x,
                                              power_generator_location.y, 0);

    power_generator->SetOrder(ORDER_POWER_ON);
    power_generator->SetOrderState(ORDER_STATE_INIT);

    UnitsManager_DeployUnit(SMLSLAB, team, nullptr, power_generator_location.x, power_generator_location.y,
                            Randomizer_Generate(ResourceManager_GetUnit(SMLSLAB).GetFrameInfo().image_count));

    UnitsManager_UpdateConnectors(&*power_generator);

    /* the start buildings work from the first turn start on, which comes before any tick */
    UnitsManager_ProcessEconomyOrders(team);

    for (uint32_t i = 0; i < units->GetCount(); ++i) {
        unit_type = *units[i];

        unit.team = team;
        unit.SetUnitType(unit_type);

        grid_x = mining_station_location.x;
        grid_y = mining_station_location.y;

        if (Access_FindReachableSpot(unit_type, &unit, &grid_x, &grid_y, range, 0, 0)) {
            team_unit = UnitsManager_DeployUnit(unit_type, team, nullptr, grid_x, grid_y, 0);

            team_unit->storage = *cargos[i];

            ++UnitsManager_TeamInfo[team].stats_units_built;

        } else {
            team_units->SetGold(team_units->GetGold() + GameManager_GetStartUnitPrice(team, i));
        }
    }

    GameManager_GameState = GAME_STATE_7_SITE_SELECT;
}

/* Whether every player has ended the turn and only computers still play.
 */
bool GameManager_IsWaitingForComputers() {
    bool result = true;

    if (GameManager_PlayMode == PLAY_MODE_TURN_BASED) {
        result = UnitsManager_TeamInfo[GameManager_ActiveTurnTeam].team_type == TEAM_TYPE_COMPUTER;

    } else {
        for (int32_t team = PLAYER_TEAM_RED; team < PLAYER_TEAM_MAX - 1; ++team) {
            const CTInfo& team_info = UnitsManager_TeamInfo[team];

            if ((team_info.team_type == TEAM_TYPE_PLAYER || team_info.team_type == TEAM_TYPE_REMOTE) &&
                !team_info.finished_turn) {
                result = false;
            }
        }
    }

    return result;
}

/* Takes the time that has passed off the turn timer. The time of players goes by the clock, that of computers by the
 * ticks of the game, so they get the same done on every machine.
 */
bool GameManager_SyncTurnTimer() {
    bool result;

    if (Remote_UpdatePauseTimer) {
        const uint64_t time_stamp = timer_get();
        int32_t seconds_elapsed;

        if (GameManager_IsWaitingForComputers()) {
            seconds_elapsed = GameManager_TurnTimerTicks / TickSchedule::TicksPerSecond;

            GameManager_TurnTimerTicks %= TickSchedule::TicksPerSecond;
            Remote_PauseTimeStamp = time_stamp;

        } else {
            seconds_elapsed = (time_stamp - Remote_PauseTimeStamp) / TIMER_FPS_TO_MS(1);

            GameManager_TurnTimerTicks = 0;
            Remote_PauseTimeStamp += seconds_elapsed * TIMER_FPS_TO_MS(1);
        }

        if (seconds_elapsed) {
            GameManager_TurnTimerValue -= seconds_elapsed;

            if (GameManager_TurnTimerValue <= 0) {
#if !defined(NDEBUG)
                GameManager_LogTurnTimeout();
#endif /* !defined(NDEBUG) */

                GameManager_UpdateTurnTimer(false, 0);
                GameManager_RequestMenuExit = true;
            }

            result = true;

        } else {
            result = false;
        }

    } else {
        result = false;
    }

    return result;
}

void GameManager_ProcessState(bool process_tick, bool clear_mouse_events) {
    if (!process_tick || GameManager_GameState == GAME_STATE_3_MAIN_MENU ||
        GameManager_GameState == GAME_STATE_7_SITE_SELECT) {
        if (GameManager_SyncTurnTimer()) {
            GameManager_DrawTurnTimer(GameManager_TurnTimerValue, true);
        }

        if (Remote_IsNetworkGame) {
            if (Remote_UiProcessTick()) {
                UnitsManager_ProcessOrders();

                ++GameManager_TurnTimerTicks;
            }

        } else {
            TickTimer_SetLastTimeStamp(timer_get());
            TickTimer_RequestTimeLimitUpdate();
        }

        ResourceManager_GetPathsManager().PollResults();
        TickTimer_UpdateTimeLimit();
        ResourceManager_GetPathsManager().DispatchJobs();
        Ai_CheckReactions();

    } else {
        GameManager_ProcessTick(false);
    }

    if (Remote_IsNetworkGame) {
        if (GameManager_AreTeamsFinishedTurn()) {
            GameManager_RequestMenuExit = true;
        }
    }

    if (clear_mouse_events) {
        MouseEvent::Clear();
    }
}

/* Whether the next tick may start. Without the timer, which only debug builds can switch off, a tick waits for path
 * jobs alone, and for those no longer than for a tick of the schedule.
 */
bool GameManager_IsTickDue() {
    bool result = Frame_IsTickDue();

#if !defined(NDEBUG)
    if (!GameManager_TimerMode && !Remote_IsNetworkGame) {
        result = result || !ResourceManager_GetPathsManager().HasDispatchedJobs();

        if (result) {
            Frame_RestartTicks();
        }

        Frame_SkipRest();
    }
#endif /* !defined(NDEBUG) */

    return result;
}

bool GameManager_IsTickRenderDue() {
#if !defined(NDEBUG)
    if (!GameManager_TimerMode && !Remote_IsNetworkGame) {
        const uint64_t time_stamp = timer_get();

        if (time_stamp - GameManager_TimerModeRenderTimeStamp < TIMER_FPS_TO_MS(Svga_GetScreenRefreshRate())) {
            return false;
        }

        GameManager_TimerModeRenderTimeStamp = time_stamp;
    }
#endif /* !defined(NDEBUG) */

    return true;
}

#if !defined(NDEBUG)
void GameManager_ToggleTimerMode() {
    if (!Remote_IsNetworkGame) {
        GameManager_TimerMode = !GameManager_TimerMode;

        MessageManager_DrawMessage(Message(GameManager_TimerMode ? "Timer mode now ON." : "Timer mode now OFF."),
                                   MESSAGE_BOX_INFO, MESSAGE_BOX_MODELESS);
    }
}

/* With the whole map drawn at every tick nothing old can stay in the picture. What looks wrong only without it is a
 * place that was not drawn again.
 */
void GameManager_ToggleWholeMapRedraw() {
    GameManager_RedrawsWholeMap = !GameManager_RedrawsWholeMap;

    MessageManager_DrawMessage(
        Message(GameManager_RedrawsWholeMap ? "Whole map redraw now ON." : "Whole map redraw now OFF."),
        MESSAGE_BOX_INFO, MESSAGE_BOX_MODELESS);
}

/* Logs why a turn of computers alone ran out of time.
 */
void GameManager_LogTurnTimeout() {
    if (AiPlayer::IsDemoMode() &&
        (GameManager_GameState == GAME_STATE_8_IN_GAME || GameManager_GameState == GAME_STATE_9_END_TURN)) {
        Ai_LogTurnTimeout();
    }
}
#endif /* !defined(NDEBUG) */

bool GameManager_ProcessTick(bool render_screen) {
    uint64_t time_stamp;
    bool result;

    if (render_screen) {
        GameManager_UpdateDrawBounds();
    }

    if (GameManager_SyncTurnTimer()) {
        GameManager_DrawTurnTimer(GameManager_TurnTimerValue);
    }

    GameManager_AdvanceFlic();

    time_stamp = timer_get();

    if (World* world = ResourceManager_GetActiveWorld(); world && world->IsFullyLoaded()) {
        world->UpdateColorAnimations(time_stamp);
    }

    time_stamp = timer_get();

    // Always poll path results regardless of frame budget
    ResourceManager_GetPathsManager().PollResults();

    if (GameManager_IsTickDue()) {
        if (GameManager_IsCheater && GameManager_PlayMode != PLAY_MODE_UNKNOWN) {
            GameManager_PunishCheater();
        }

        if (Remote_IsNetworkGame) {
            Remote_Synchronize();
        }

        Frame_CountTick();

        TickTimer_SetLastTimeStamp(time_stamp);
        TickTimer_RequestTimeLimitUpdate();

        if (GameManager_GameState != GAME_STATE_11_TURN_ACTIVE) {
            UnitsManager_ProcessOrders();

            ++GameManager_TurnTimerTicks;
        }

        if (GameManager_IsTickRenderDue()) {
#if !defined(NDEBUG)
            if (GameManager_RedrawsWholeMap) {
                GameManager_UpdateDrawBounds();
            }
#endif /* !defined(NDEBUG) */

            GameManager_RenderMap();
        }

        if (GameManager_GameState != GAME_STATE_11_TURN_ACTIVE && !UnitsManager_OrdersPending) {
            TickTimer_UpdateTimeLimit();

            if (GameManager_UpdateFlag) {
                Ai_CheckReactions();
            }

            GameManager_UpdateFlag = !GameManager_UpdateFlag;

            ResourceManager_GetPathsManager().DispatchJobs();
            Ai_CheckReactions();
            Ai_CheckEndTurn();
        }

        result = true;

    } else {
        if (render_screen || GameManager_RenderEnable || GameManager_GridOffset.x || GameManager_GridOffset.y) {
            GameManager_RenderMap();
        }

        if (Remote_IsNetworkGame) {
            Remote_ProcessNetPackets();
        }

        result = false;
    }

    return result;
}

void GameManager_GuiSwitchTeam(uint16_t team) {
    CTInfo* team_info;

    team_info = &UnitsManager_TeamInfo[team];

    team_info->selected_unit = GameManager_SelectedUnit;
    team_info->zoom_level = Gfx_ZoomLevel;
    team_info->camera_position.x = GameManager_MapViewCenter.x;
    team_info->camera_position.y = GameManager_MapViewCenter.y;
    team_info->display_button_range = GameManager_DisplayButtonRange;
    team_info->display_button_scan = GameManager_DisplayButtonScan;
    team_info->display_button_status = GameManager_DisplayButtonStatus;
    team_info->display_button_colors = GameManager_DisplayButtonColors;
    team_info->display_button_hits = GameManager_DisplayButtonHits;
    team_info->display_button_names = GameManager_DisplayButtonNames;
    team_info->display_button_ammo = GameManager_DisplayButtonAmmo;
    team_info->display_button_minimap_2x = GameManager_DisplayButtonMinimap2x;
    team_info->display_button_minimap_tnt = GameManager_DisplayButtonMinimapTnt;
    team_info->display_button_grid = GameManager_DisplayButtonGrid;
    team_info->display_button_survey = GameManager_DisplayButtonSurvey;
}

void GameManager_EnableMainMenu(UnitInfo* unit) {
    if (!GameManager_IsMainMenuEnabled && GameManager_DisplayControlsInitialized) {
        Gamemanager_FlicButton->Enable();

        for (uint32_t i = 0; i < sizeof(GameManager_MenuItems) / sizeof(struct MenuGuiItem); ++i) {
            GameManager_MenuItems[i].button->SetRestState(GameManager_MenuItems[i].disabled);
            GameManager_MenuItems[i].button->Enable();
        }

        if (GameManager_PlayMode) {
            GameManager_MenuClickEndTurnButton(GameManager_GameState == GAME_STATE_8_IN_GAME);
        } else {
            GameManager_MenuClickEndTurnButton(UnitsManager_TeamInfo[GameManager_ActiveTurnTeam].team_type ==
                                               TEAM_TYPE_PLAYER);
        }

        if (GameManager_GameState != GAME_STATE_9_END_TURN || GameManager_PlayMode != PLAY_MODE_UNKNOWN) {
            bool flag = true;

            for (int32_t team = PLAYER_TEAM_RED; team < PLAYER_TEAM_MAX - 1; ++team) {
                if (UnitsManager_TeamInfo[team].team_type == TEAM_TYPE_PLAYER) {
                    flag = false;
                    break;
                }
            }

            if (UnitsManager_TeamInfo[GameManager_PlayerTeam].team_type == TEAM_TYPE_PLAYER || flag) {
                if (unit) {
                    GameManager_MenuUnitSelect(unit);
                }
            }
        }

        GameManager_IsMainMenuEnabled = true;
    }
}

void GameManager_DisableMainMenu() {
    if (GameManager_IsMainMenuEnabled) {
        GameManager_MenuDeleteFlic();

        Gamemanager_FlicButton->Disable();

        for (uint32_t i = 0; i < sizeof(GameManager_MenuItems) / sizeof(struct MenuGuiItem); ++i) {
            if (GameManager_MenuItems[i].button) {
                GameManager_MenuItems[i].button->Disable();
            }
        }

        GameManager_IsMainMenuEnabled = false;
    }
}

bool GameManager_ProcessTextInput(int32_t key) {
    bool result;

    if (!GameManager_TextInput.empty() && key >= 0 && key <= 255) {
        if (GameManager_TextInput.size() < 30) {
            switch (key) {
                case GNW_KB_KEY_BACKSPACE: {
                    GameManager_TextInput.pop_back();
                } break;

                case GNW_KB_KEY_RETURN: {
                    MessageManager_ClearMessageBox();
                    GameManager_ProcessCheatCodes();
                    GameManager_TextInput.clear();
                } break;

                case GNW_KB_KEY_ESCAPE: {
                    MessageManager_ClearMessageBox();
                    GameManager_TextInput.clear();
                } break;

                default: {
                    GameManager_TextInput += static_cast<char>(input_key_to_upper(key));
                } break;
            }

            MessageManager_DrawMessage(Message(GameManager_TextInput), MESSAGE_BOX_INFO, MESSAGE_BOX_MODELESS);

            result = true;

        } else {
            GameManager_TextInput.clear();

            result = false;
        }

    } else {
        result = false;
    }

    return result;
}

bool GameManager_DebugDelayedEndTurn(SmartList<UnitInfo>& units) {
    bool result{false};
    const char* const GameManager_OrderStatusMessages[] = {
        _(1f51), _(e96b), _(8dac), _(1d99), _(87c5), _(0010), _(2200), _(feff), _(2c8d), _(ce0f), _(dfe7),
        _(0664), _(5ece), _(68b7), _(6553), _(dc38), _(ab01), _(e2c5), _(1469), _(a4b3), _(5e16), _(6172),
        _(7bcd), _(5f83), _(8115), _(e843), _(7508), _(d80d), _(85f8), _(1925), _(bc06), _(c331)};

    for (auto it = units.Begin(), it_end = units.End(); it != it_end; ++it) {
        if ((*it).GetOrder() == ORDER_FIRE || (*it).GetOrder() == ORDER_EXPLODE ||
            ((*it).GetOrder() == ORDER_MOVE && (*it).GetOrderState() != ORDER_STATE_EXECUTING_ORDER) ||
            ((*it).GetOrder() == ORDER_MOVE_TO_UNIT && (*it).GetOrderState() != ORDER_STATE_EXECUTING_ORDER)) {
            MessageManager_DrawMessage(Message(0xdcc6)
                                           .AddUnit("unit", (*it).GetMessageUnit())
                                           .AddPoint("place", Point((*it).grid_x, (*it).grid_y))
                                           .AddText("status", GameManager_OrderStatusMessages[(*it).GetOrder()]),
                                       MESSAGE_BOX_INFO, MESSAGE_BOX_MODELESS);

            result = true;
            break;
        }
    }

    return result;
}

void GameManager_ProcessKey() {
    CTInfo* team_info;
    int32_t key;

    team_info = &UnitsManager_TeamInfo[GameManager_PlayerTeam];
    key = get_input();

    if (GameManager_TextEditUnitName && GameManager_TextEditUnitName->ProcessKeyPress(key)) {
        if (key == GNW_KB_KEY_RETURN) {
            /* a unit whose name the player has left as it was still has none of its own, and so follows the language */
            if (GameManager_UnitName != GameManager_SelectedUnit->GetName()) {
                GameManager_SelectedUnit->SetName(GameManager_UnitName);

                if (Remote_IsNetworkGame) {
                    Remote_SendNetPacket_43(&*GameManager_SelectedUnit, GameManager_UnitName);
                }
            }
        }

        if (key == GNW_KB_KEY_RETURN || key == GNW_KB_KEY_ESCAPE) {
            GameManager_CloseUnitNameField();
        }

        key = -1;
    }

    if (GameManager_ProcessTextInput(key)) {
        key = -1;
    }

    GameManager_IsShiftKeyPressed = input_is_shift_pressed();
    GameManager_IsCtrlKeyPressed = input_is_ctrl_pressed();

    if (GameManager_RequestMenuExit) {
        // the timer ends only the turn of a team whose turn it is
        if (!GameManager_CanEndTurn(GameManager_PlayerTeam)) {
            for (int32_t team = 0; team < PLAYER_TEAM_MAX - 1; ++team) {
                if (UnitsManager_TeamInfo[team].team_type == TEAM_TYPE_COMPUTER && GameManager_CanEndTurn(team)) {
                    GameManager_RefreshOrders(team, true);
                }
            }

        } else if (UnitsManager_TeamInfo[GameManager_PlayerTeam].team_type == TEAM_TYPE_PLAYER ||
                   UnitsManager_TeamInfo[GameManager_PlayerTeam].team_type == TEAM_TYPE_COMPUTER) {
            GameManager_DisableMainMenu();

            if (MessageManager_MessageBox_IsActive) {
                key = GNW_KB_KEY_ESCAPE;

            } else if (!QuickBuild_MenuActive && !GameManager_Progress1) {
                key = 1003;
            }
        }
    }

    if (key > 0 && key < GNW_INPUT_PRESS) {
        GameManager_SiteSelectReleaseEvent = false;
    }

    switch (key) {
        case GNW_KB_KEY_KP_ENTER: {
            if (GameManager_GameState == GAME_STATE_7_SITE_SELECT) {
                MessageManager_ClearMessageBox();

                if (Ai_SelectStartingPosition(GameManager_ActiveTurnTeam)) {
                    GameManager_MapViewCenter.x =
                        UnitsManager_TeamMissionSupplies[GameManager_ActiveTurnTeam].starting_position.x;
                    GameManager_MapViewCenter.y =
                        UnitsManager_TeamMissionSupplies[GameManager_ActiveTurnTeam].starting_position.y;

                    UnitsManager_TeamInfo[GameManager_ActiveTurnTeam].camera_position.x = GameManager_MapViewCenter.x;
                    UnitsManager_TeamInfo[GameManager_ActiveTurnTeam].camera_position.y = GameManager_MapViewCenter.y;

                    UnitsManager_TeamInfo[GameManager_ActiveTurnTeam].zoom_level = 64;

                    GameManager_GameState = GAME_STATE_13_SITE_SELECTED;

                } else {
                    MessageManager_DrawMessage(Message(0x21a3), MESSAGE_BOX_INFO, MESSAGE_BOX_MODELESS);
                }

            } else if (GameManager_DemoMode) {
                GameManager_GameState = GAME_STATE_3_MAIN_MENU;
                return;
            }

            if (GameManager_IsMainMenuEnabled && GameManager_CanEndTurn(GameManager_PlayerTeam)) {
                ResourceManager_GetSoundManager().PlaySfx(MBUTT0);
                GameManager_ResetRenderState();

                if (!GameManager_RefreshOrders(GameManager_PlayerTeam, GameManager_RequestMenuExit)) {
                    GameManager_MenuClickEndTurnButton(true);
                }
            }
        } break;

        case GNW_KB_KEY_ESCAPE: {
            if (GameManager_GameState == GAME_STATE_7_SITE_SELECT) {
                GameManager_GameState = GAME_STATE_14_EXIT_SITE_SELECT;

            } else if (QuickBuild_MenuActive) {
#if !defined(NDEBUG)
                UnitsManager_DestroyUnit(QuickBuild_PreviewUnit.Get(), false);
                QuickBuild_MenuActive = false;

                QuickBuild_Menu();
#endif /* !defined(NDEBUG) */
            } else if (GameManager_Progress1) {
                GameManager_Progress1 = false;

            } else if (GameManager_PopupButtons.popup_count) {
                GameManager_DeinitPopupButtons(false);

            } else if (MessageManager_MessageBox_IsActive) {
                MessageManager_ClearMessageBox();

            } else if (GameManager_DemoMode) {
                GameManager_GameState = GAME_STATE_3_MAIN_MENU;

            } else if (OKCancelMenu_Menu(_(d2f1))) {
                GameManager_GameState = GAME_STATE_3_MAIN_MENU;
            }
        } break;

        case GNW_KB_KEY_SPACE: {
            if (GameManager_DemoMode) {
                GameManager_GameState = GAME_STATE_3_MAIN_MENU;
            }
        } break;

        case GNW_KB_KEY_KP_PLUS:
        case GNW_KB_KEY_EQUALS: {
            if (GameManager_IsMainMenuEnabled) {
                GameManager_UpdateMainMapView(MAP_VIEW_ZOOM, Gfx_ZoomLevel + 1, 0, false);
            }
        } break;

        case GNW_KB_KEY_KP_MINUS: {
            if (GameManager_IsMainMenuEnabled) {
                GameManager_UpdateMainMapView(MAP_VIEW_ZOOM, Gfx_ZoomLevel - 1, 0, false);
            }
        } break;

        case GNW_KB_KEY_SHIFT_DIVIDE:
        case 1019: {
            GameManager_MenuClickHelpButton();
        } break;

        case GNW_KB_KEY_F:
        case GNW_KB_KEY_SHIFT_F:
        case 1014: {
            GameManager_MenuClickFindButton();
        } break;

        case GNW_KB_KEY_G:
        case GNW_KB_KEY_SHIFT_G:
        case 1033: {
            ResourceManager_GetSoundManager().PlaySfx(IGRID0);
            GameManager_MenuClickGridButton(!GameManager_DisplayButtonGrid);
        } break;

        case GNW_KB_KEY_LEFTBRACKET: {
            GameManager_TextInput = "[";
        } break;

        case GNW_KB_KEY_LALT_F:
        case 1004: {
            if (GameManager_IsMainMenuEnabled) {
                GameManager_MenuClickFileButton(true);
            }
        } break;

        case GNW_KB_KEY_LALT_L: {
            if (GameManager_IsMainMenuEnabled) {
                if (Remote_IsNetworkGame) {
                    MessageManager_DrawMessage(Message(0x5504), MESSAGE_BOX_WARNING, MESSAGE_BOX_MODAL, true);

                } else {
                    GameManager_SaveLoadGame(false);
                }
            }
        } break;

        case GNW_KB_KEY_LALT_P: {
            PauseMenu_Menu();
        } break;

        case GNW_KB_KEY_LALT_S: {
            if (GameManager_IsMainMenuEnabled) {
                GameManager_SaveLoadGame(true);
            }
        } break;

        case GNW_KB_KEY_LALT_Z: {
#if !defined(NDEBUG)
            if (GameManager_IsMainMenuEnabled) {
                GameManager_DeinitPopupButtons(false);

                if (QuickBuild_MenuActive) {
                    UnitsManager_DestroyUnit(QuickBuild_PreviewUnit.Get(), false);
                    QuickBuild_MenuActive = false;
                }

                QuickBuild_Menu();
            }
#endif /* !defined(NDEBUG) */
        } break;

        case GNW_KB_KEY_LALT_X: {
            if (OKCancelMenu_Menu(_(ecbd))) {
                GameManager_GameState = GAME_STATE_3_MAIN_MENU;
                GameManager_DeinitPopupButtons(false);
            }
        } break;

        case GNW_KB_KEY_F1: {
            if ((GameManager_IsMainMenuEnabled ||
                 UnitsManager_TeamInfo[GameManager_PlayerTeam].team_type != TEAM_TYPE_PLAYER) &&
                GameManager_SpottedEnemyPosition.x != -1) {
                GameManager_ManagePlayerAction();
                GameManager_UpdateMainMapView(MAP_VIEW_CENTER, GameManager_SpottedEnemyPosition.x,
                                              GameManager_SpottedEnemyPosition.y);

                if (GameManager_UnknownUnit3 != nullptr &&
                    GameManager_UnknownUnit3->IsVisibleToTeam(GameManager_PlayerTeam)) {
                    MessageManager_ClearMessageBox();
                    GameManager_MenuUnitSelect(&*GameManager_UnknownUnit3);
                } else {
                    MessageManager_DrawMessage(Message(0x10eb), MESSAGE_BOX_INFO, MESSAGE_BOX_MODELESS);
                }
            }
        } break;

        case GNW_KB_KEY_LALT_F3: {
#if !defined(NDEBUG)
            TaskDebugger_SetDebugMode();
#endif /* !defined(NDEBUG) */
        } break;

        case GNW_KB_KEY_LALT_T: {
#if !defined(NDEBUG)
            GameManager_ToggleTimerMode();
#endif /* !defined(NDEBUG) */
        } break;

        case GNW_KB_KEY_LALT_D: {
#if !defined(NDEBUG)
            if (GameManager_SelectedUnit && OrderGate_AdmitRequest(GameManager_SelectedUnit.Get(), ORDER_REQUEST_DEATH,
                                                                   ORDER_EXPLODE, ORDER_STATE_EXPLODE)) {
                UnitsManager_SetNewOrder(GameManager_SelectedUnit.Get(), ORDER_REQUEST_DEATH, ORDER_EXPLODE,
                                         ORDER_STATE_EXPLODE);
                GameManager_AutoSelectNext(GameManager_SelectedUnit.Get());
            }
#endif /* !defined(NDEBUG) */
        } break;

        case GNW_KB_KEY_LALT_F2: {
#if !defined(NDEBUG)
            {
                if (!GameManager_DebugDelayedEndTurn(UnitsManager_MobileLandSeaUnits) &&
                    !GameManager_DebugDelayedEndTurn(UnitsManager_MobileAirUnits) &&
                    !GameManager_DebugDelayedEndTurn(UnitsManager_StationaryUnits) &&
                    !GameManager_DebugDelayedEndTurn(UnitsManager_GroundCoverUnits) &&
                    !GameManager_DebugDelayedEndTurn(UnitsManager_ParticleUnits)) {
                    MessageManager_DrawMessage(Message("Turn end is NOT delayed by units."), MESSAGE_BOX_INFO,
                                               MESSAGE_BOX_MODELESS);
                }
            }
#endif /* !defined(NDEBUG) */
        } break;

#if !defined(NDEBUG)
        case GNW_KB_KEY_CTRL_F2: {
            TacticalOverlay_Toggle();
            GameManager_UpdateDrawBounds();
        } break;

        case GNW_KB_KEY_CTRL_F3: {
            TacticalOverlay_CycleTeam();
            GameManager_UpdateDrawBounds();
        } break;

        case GNW_KB_KEY_LALT_F9: {
            GameManager_ToggleWholeMapRedraw();
        } break;
#endif /* !defined(NDEBUG) */

        case GNW_KB_KEY_CTRL_1:
        case GNW_KB_KEY_CTRL_2:
        case GNW_KB_KEY_CTRL_3:
        case GNW_KB_KEY_CTRL_4:
        case GNW_KB_KEY_CTRL_5:
        case GNW_KB_KEY_CTRL_6:
        case GNW_KB_KEY_CTRL_7: {
#if !defined(NDEBUG)
            TacticalOverlay_SetMode(key - GNW_KB_KEY_CTRL_1 + 1);
            GameManager_UpdateDrawBounds();
#endif /* !defined(NDEBUG) */
        } break;

        case GNW_KB_KEY_F5:
        case GNW_KB_KEY_F6:
        case GNW_KB_KEY_F7:
        case GNW_KB_KEY_F8: {
            if (GameManager_IsMainMenuEnabled) {
                if (team_info->screen_locations[key - GNW_KB_KEY_F5].x != -1) {
                    GameManager_UpdateMainMapView(MAP_VIEW_CENTER, team_info->screen_locations[key - GNW_KB_KEY_F5].x,
                                                  team_info->screen_locations[key - GNW_KB_KEY_F5].y);
                }
            }
        } break;

        case GNW_KB_KEY_UP: {
            GameManager_ArrowKeyFlags |= 1;
        } break;

        case GNW_KB_KEY_LEFT: {
            GameManager_ArrowKeyFlags |= 4;
        } break;

        case GNW_KB_KEY_RIGHT: {
            GameManager_ArrowKeyFlags |= 8;
        } break;

        case GNW_KB_KEY_DOWN: {
            GameManager_ArrowKeyFlags |= 2;
        } break;

        case GNW_KB_KEY_LALT_F5:
        case GNW_KB_KEY_LALT_F6:
        case GNW_KB_KEY_LALT_F7:
        case GNW_KB_KEY_LALT_F8: {
            team_info->screen_locations[key - GNW_KB_KEY_LALT_F5].x = GameManager_MapViewCenter.x;
            team_info->screen_locations[key - GNW_KB_KEY_LALT_F5].y = GameManager_MapViewCenter.y;

            MessageManager_DrawMessage(Message(0x7615), MESSAGE_BOX_INFO, MESSAGE_BOX_MODELESS);
        } break;

        case 1003: {
            ResourceManager_GetSoundManager().PlaySfx(MBUTT0);
            GameManager_ResetRenderState();

            if (GameManager_CanEndTurn(GameManager_PlayerTeam) &&
                !GameManager_RefreshOrders(GameManager_PlayerTeam, GameManager_RequestMenuExit)) {
                GameManager_MenuClickEndTurnButton(true);
            }
        } break;

        case 1005: {
            GameManager_MenuClickPreferencesButton();
        } break;

        case 1007: {
            GameManager_MenuClickPlayFlicButton();
        } break;

        case 1008: {
            GameManager_MenuClickPauseFlicButton();
        } break;

        case 1015: {
            ResourceManager_GetSoundManager().PlaySfx(MBUTT0);
            GameManager_MenuClickLockButton(!GameManager_DisplayButtonLock);
        } break;

        case 1016: {
            GameManager_SetPanelButtonState(MENU_GUI_ITEM_PREV_BUTTON, false);
            GameManager_SelectNextUnit(0);
            GameManager_MenuClickFindButton();
        } break;

        case 1017: {
            GameManager_SetPanelButtonState(MENU_GUI_ITEM_DONE_BUTTON, false);

            // the units go on with their orders in the player's turn only, the selected unit if it takes the order
            if (GameManager_IsShiftKeyPressed &&
                UnitsManager_TeamInfo[GameManager_PlayerTeam].team_type == TEAM_TYPE_PLAYER) {
                if (GameManager_IsPlayerTurn()) {
                    Access_RenewAttackOrders(UnitsManager_MobileLandSeaUnits, GameManager_PlayerTeam);
                    Access_RenewAttackOrders(UnitsManager_MobileAirUnits, GameManager_PlayerTeam);
                }

            } else if (GameManager_SelectedUnit != nullptr &&
                       GameManager_SelectedUnit->team == GameManager_PlayerTeam &&
                       UnitsManager_TeamInfo[GameManager_PlayerTeam].team_type == TEAM_TYPE_PLAYER) {
                if (GameManager_IsPlayerOrderAdmitted(&*GameManager_SelectedUnit)) {
                    UnitsManager_PerformAction(&*GameManager_SelectedUnit);
                }

            } else {
                GameManager_SelectNextUnit(1);
                GameManager_MenuClickFindButton();
            }
        } break;

        case 1018: {
            GameManager_SetPanelButtonState(MENU_GUI_ITEM_NEXT_BUTTON, false);
            GameManager_SelectNextUnit(1);
            GameManager_MenuClickFindButton();
        } break;

        case 1020: {
            GameManager_ManagePlayerAction();
            GameManager_MenuClickReportButton();
        } break;

        case 1021: {
            GameManager_ManagePlayerAction();
            GameManager_MenuClickChatGoalButton();
        } break;

        case 1026: {
            ResourceManager_GetSoundManager().PlaySfx(ISURV0);
            GameManager_MenuClickSurveyButton(!GameManager_DisplayButtonSurvey);
        } break;

        case 1027: {
            ResourceManager_GetSoundManager().PlaySfx(ISTAT0);
            GameManager_MenuClickStatusButton(!GameManager_DisplayButtonStatus);
        } break;

        case 1028: {
            ResourceManager_GetSoundManager().PlaySfx(ICOLO0);
            GameManager_MenuClickColorsButton(!GameManager_DisplayButtonColors);
        } break;

        case 1029: {
            ResourceManager_GetSoundManager().PlaySfx(IHITS0);
            GameManager_MenuClickHitsButton(!GameManager_DisplayButtonHits);
        } break;

        case 1030: {
            ResourceManager_GetSoundManager().PlaySfx(IAMMO0);
            GameManager_MenuClickAmmoButton(!GameManager_DisplayButtonAmmo);
        } break;

        case 1031: {
            ResourceManager_GetSoundManager().PlaySfx(IRANG0);
            GameManager_MenuClickRangeButton(!GameManager_DisplayButtonRange);
        } break;

        case 1032: {
            ResourceManager_GetSoundManager().PlaySfx(IVISI0);
            GameManager_MenuClickScanButton(!GameManager_DisplayButtonScan);
        } break;

        case 1034: {
            ResourceManager_GetSoundManager().PlaySfx(INAME0);
            GameManager_MenuClickNamesButton(!GameManager_DisplayButtonNames);
        } break;

        case 1036: {
            ResourceManager_GetSoundManager().PlaySfx(IAMMO0);
            GameManager_MenuClickMinimap2xButton(!GameManager_DisplayButtonMinimap2x);
        } break;

        case 1037: {
            ResourceManager_GetSoundManager().PlaySfx(IAMMO0);
            GameManager_MenuClickMinimapTntButton(!GameManager_DisplayButtonMinimapTnt);
        } break;

        default: {
            if (!GameManager_ProcessPopupMenuInput(key) && key >= GNW_INPUT_PRESS &&
                !GameManager_SiteSelectReleaseEvent) {
                if (GameManager_GameState == GAME_STATE_7_SITE_SELECT) {
                    if (key == GNW_KB_KEY_SHIFT_DIVIDE && GameManager_LandingSequence.button_1) {
                        GameManager_LandingSequence.button_1->PlaySound();

                    } else if (GameManager_LandingSequence.button_2) {
                        GameManager_LandingSequence.button_2->PlaySound();
                    }

                } else {
                    ResourceManager_GetSoundManager().PlaySfx(MBUTT0);
                }

                GameManager_SiteSelectReleaseEvent = true;
            }
        } break;
    }
}

int32_t GameManager_GetBuilderUnitCursor(UnitInfo* unit1, int32_t grid_x, int32_t grid_y, UnitInfo* unit2) {
    int32_t result;

    if (unit1->GetOrderState() == ORDER_STATE_UNIT_READY) {
        if (unit1->IsHoldingFinishedUnit() && GameManager_IsUnitNextToPosition(unit1->GetParent(), grid_x, grid_y) &&
            Access_IsAccessible(unit1->GetUnitType(), GameManager_PlayerTeam, grid_x, grid_y,
                                AccessModifier_SameClassBlocks)) {
            result = CURSOR_UNIT_GO;

        } else if (unit2) {
            result = CURSOR_FRIEND;

        } else {
            result = CURSOR_UNIT_NO_GO;
        }

    } else if (unit1->GetOrderState() == ORDER_STATE_SELECT_SITE) {
        int32_t unit_grid_x;
        int32_t unit_grid_y;
        int32_t target_grid_x;
        int32_t target_grid_y;

        unit_grid_x = unit1->grid_x;
        unit_grid_y = unit1->grid_y;

        if (unit1->GetUnitType() == ENGINEER) {
            target_grid_x = grid_x;
            target_grid_y = grid_y;

        } else {
            if (unit_grid_x <= grid_x) {
                if (unit_grid_x >= grid_x) {
                    target_grid_x = GameManager_TempTape->grid_x;

                } else {
                    target_grid_x = unit_grid_x;
                }

            } else {
                target_grid_x = unit_grid_x - 1;
            }

            if (unit_grid_y <= grid_y) {
                if (unit_grid_y >= grid_y) {
                    target_grid_y = GameManager_TempTape->grid_y;

                } else {
                    target_grid_y = unit_grid_y;
                }

            } else {
                target_grid_y = unit_grid_y - 1;
            }
        }

        if (unit1->GetUnitType() == MASTER) {
            if (UnitsManager_IsMasterBuilderPlaceable(unit1, target_grid_x, target_grid_y)) {
                UnitsManager_MoveUnit(&*GameManager_TempTape, target_grid_x, target_grid_y);

                if (target_grid_x <= grid_x && target_grid_x + 1 >= grid_x && target_grid_y <= grid_y &&
                    target_grid_y + 1 >= grid_y) {
                    result = CURSOR_MAP2;

                } else {
                    result = CURSOR_UNIT_NO_GO;
                }

            } else {
                result = CURSOR_UNIT_NO_GO;
            }

        } else if (UnitsManager_MoveUnitAndParent(&*GameManager_TempTape, target_grid_x, target_grid_y)) {
            if (unit1->GetUnitType() == ENGINEER) {
                if (grid_x == unit_grid_x || grid_y == unit_grid_y) {
                    UnitsManager_MoveUnit(&*GameManager_TempTape, target_grid_x, target_grid_y);

                    result = CURSOR_MAP2;

                } else {
                    result = CURSOR_UNIT_NO_GO;
                }

            } else {
                UnitsManager_MoveUnit(&*GameManager_TempTape, target_grid_x, target_grid_y);

                if (target_grid_x <= grid_x && target_grid_x + 1 >= grid_x && target_grid_y <= grid_y &&
                    target_grid_y + 1 >= grid_y) {
                    result = CURSOR_MAP2;

                } else {
                    result = CURSOR_UNIT_NO_GO;
                }
            }

        } else {
            result = CURSOR_UNIT_NO_GO;
        }

    } else if (unit2) {
        result = CURSOR_FRIEND;

    } else {
        result = CURSOR_UNIT_NO_GO;
    }

    return result;
}

int32_t GameManager_GetAirUnitCursor(UnitInfo* unit1, int32_t grid_x, int32_t grid_y, UnitInfo* unit2) {
    UnitInfo* parent;
    int32_t result;

    parent = unit1->GetParent();

    if (GameManager_IsActivationAdmitted(unit1) && GameManager_IsUnitNextToPosition(parent, grid_x, grid_y) &&
        Access_IsAccessible(unit1->GetUnitType(), GameManager_PlayerTeam, grid_x, grid_y,
                            AccessModifier_SameClassBlocks)) {
        if ((unit1->flags & MOBILE_AIR_UNIT) && parent->grid_x <= grid_x && (parent->grid_x) + 1 >= grid_x &&
            parent->grid_y <= grid_y && (parent->grid_y) + 1 >= grid_y) {
            result = CURSOR_FRIEND;

        } else {
            result = CURSOR_ACTIVATE;
        }

    } else if (unit2) {
        result = CURSOR_FRIEND;

    } else {
        result = CURSOR_UNIT_NO_GO;
    }

    return result;
}

/* Whether the player can have the container of the stored unit activate it: the container takes the player's orders,
 * and the unit is ready to leave.
 */
bool GameManager_IsActivationAdmitted(UnitInfo* unit) {
    const UnitInfo* const parent = unit->GetParent();

    return parent && OrderGate_Admit(parent, ORDER_ISSUER_PLAYER, GameManager_PlayerTeam) &&
           UnitsManager_IsReadyToLeave(unit);
}

/* Gives the unit that a transfer from the unit to the chosen unit goes to: the chosen unit, or for a mobile unit that
 * chose a building, a building of its complex that takes the same cargo.
 */
UnitInfo* GameManager_GetTransferPartner(UnitInfo* unit, UnitInfo* chosen_unit) {
    UnitInfo* result{nullptr};

    if (UnitsManager_IsValidPartner(unit, chosen_unit, ORDER_TRANSFER)) {
        result = chosen_unit;

    } else if (!(unit->flags & STATIONARY) && (chosen_unit->flags & STATIONARY) && chosen_unit->GetComplex()) {
        for (auto it = UnitsManager_StationaryUnits.Begin(), it_end = UnitsManager_StationaryUnits.End();
             it != it_end && !result; ++it) {
            if ((*it).GetComplex() == chosen_unit->GetComplex() &&
                UnitsManager_IsValidPartner(unit, it->Get(), ORDER_TRANSFER)) {
                result = it->Get();
            }
        }
    }

    return result;
}

int32_t GameManager_GetUnitActionCursor(UnitInfo* unit1, int32_t grid_x, int32_t grid_y, UnitInfo* unit2) {
    int32_t result;

    uint32_t flags = GameManager_MaxSpy ? AccessModifier_IgnoreVisibility : AccessModifier_NoModifiers;

    if (Access_IsAccessible(unit1->GetUnitType(), GameManager_PlayerTeam, grid_x, grid_y,
                            AccessModifier_SameClassBlocks | flags)) {
        if (unit2 && (unit2->flags & MOBILE_AIR_UNIT)) {
            result = CURSOR_FRIEND;

        } else if (unit1->GetOrder() == ORDER_CLEAR) {
            result = CURSOR_UNIT_NO_GO;

        } else if (GameManager_IsShiftKeyPressed) {
            result = CURSOR_WAY;

        } else {
            result = CURSOR_UNIT_GO;
        }

    } else if (unit2) {
        if (unit1->cursor == CURSOR_ARROW_SW && unit1->storage < unit1->GetBaseValues()->GetAttribute(ATTRIB_STORAGE)) {
            GameManager_Unit = Access_GetTeamUnit(grid_x, grid_y, GameManager_PlayerTeam, MOBILE_LAND_UNIT);

            if (GameManager_Unit && UnitsManager_IsWaitingPassenger(unit1, GameManager_Unit)) {
                if (unit1->GetUnitType() == CLNTRANS &&
                    (GameManager_Unit->GetUnitType() == COMMANDO || GameManager_Unit->GetUnitType() == INFANTRY)) {
                    result = CURSOR_LOAD;

                } else if (unit1->GetUnitType() == SEATRANS) {
                    result = CURSOR_LOAD;

                } else if (unit2) {
                    result = CURSOR_FRIEND;

                } else {
                    result = CURSOR_UNIT_NO_GO;
                }

            } else if (unit2) {
                result = CURSOR_FRIEND;

            } else {
                result = CURSOR_UNIT_NO_GO;
            }

        } else if (unit1->cursor == CURSOR_HIDDEN) {
            result = CURSOR_FRIEND;

        } else {
            GameManager_Unit = Access_GetUnit2(grid_x, grid_y, GameManager_PlayerTeam);

            if (GameManager_Unit && GameManager_IsUnitNextToPosition(unit1, grid_x, grid_y)) {
                switch (unit1->cursor) {
                    case CURSOR_ARROW_NE: {
                        if (GameManager_GetTransferPartner(unit1, GameManager_Unit) ||
                            UnitsManager_IsOfferedPartner(unit1, GameManager_Unit, ORDER_TRANSFER)) {
                            result = CURSOR_TRANSFER;

                        } else {
                            result = CURSOR_FRIEND;
                        }
                    } break;

                    case CURSOR_ARROW_E: {
                        if (UnitsManager_IsOfferedPartner(unit1, GameManager_Unit, ORDER_REPAIR)) {
                            result = CURSOR_REPAIR;

                        } else {
                            result = CURSOR_FRIEND;
                        }
                    } break;

                    case CURSOR_ARROW_S: {
                        if (UnitsManager_IsOfferedPartner(unit1, GameManager_Unit, ORDER_RELOAD)) {
                            result = CURSOR_RELOAD;

                        } else {
                            result = CURSOR_FRIEND;
                        }
                    } break;

                    default: {
                        result = CURSOR_FRIEND;
                    } break;
                }

            } else {
                result = CURSOR_FRIEND;
            }
        }

    } else {
        result = CURSOR_UNIT_NO_GO;
    }

    return result;
}

bool GameManager_IsValidTransferTarget(UnitInfo* unit1, UnitInfo* unit2) {
    bool result;

    if (unit1 != unit2) {
        SmartPointer<Complex> complex;
        int32_t grid_x;
        int32_t grid_y;

        grid_x = unit1->grid_x;
        grid_y = unit1->grid_y;

        complex = unit2->GetComplex();

        if (complex != nullptr) {
            for (auto it = UnitsManager_StationaryUnits.Begin(), it_end = UnitsManager_StationaryUnits.End();
                 it != it_end; ++it) {
                if (complex == (*it).GetComplex() && GameManager_IsUnitNextToPosition(it->Get(), grid_x, grid_y)) {
                    return true;
                }
            }

            result = false;

        } else {
            result = GameManager_IsUnitNextToPosition(unit2, grid_x, grid_y);
        }

    } else {
        result = false;
    }

    return result;
}

bool GameManager_IsValidStealTarget(UnitInfo* unit1, UnitInfo* unit2) {
    bool result;

    if (!UnitsManager_IsValidStealthTarget(unit1, unit2, ORDER_AWAIT_STEAL_UNIT)) {
        result = false;

    } else {
        Cursor_DrawStealthActionChanceCursor(
            UnitsManager_GetStealthChancePercentage(unit1, unit2, ORDER_AWAIT_STEAL_UNIT), CURSOR_STEAL);

        result = true;
    }

    return result;
}

bool GameManager_IsValidDisableTarget(UnitInfo* unit1, UnitInfo* unit2) {
    bool result;

    if (!UnitsManager_IsValidStealthTarget(unit1, unit2, ORDER_AWAIT_DISABLE_UNIT)) {
        result = false;

    } else {
        Cursor_DrawStealthActionChanceCursor(
            UnitsManager_GetStealthChancePercentage(unit1, unit2, ORDER_AWAIT_DISABLE_UNIT), CURSOR_DISABLE);

        result = true;
    }

    return result;
}

int32_t GameManager_GetMilitaryCursor(UnitInfo* unit, int32_t grid_x, int32_t grid_y) {
    if (GameManager_SelectedUnit->delayed_reaction) {
        return CURSOR_UNIT_NO_GO;
    }

    if (GameManager_SelectedUnit->GetUnitType() != COMMANDO) {
        if (GameManager_SelectedUnit->weapon != 2) {
            return CURSOR_UNIT_NO_GO;
        }

        if (GameManager_SelectedUnit->ammo == 0) {
            if (GameManager_SelectedUnit->GetUnitList() == nullptr) {
                return CURSOR_UNIT_NO_GO;
            }
        }
    }

    {
        UnitInfo* target = Access_GetAttackTarget(GameManager_SelectedUnit.Get(), grid_x, grid_y);

        if (target) {
            if (GameManager_SelectedUnit->GetUnitType() == COMMANDO && GameManager_SelectedUnit->targeting_mode == 0) {
                if (GameManager_IsUnitNextToPosition(GameManager_SelectedUnit.Get(), grid_x, grid_y)) {
                    if (GameManager_SelectedUnit->cursor == CURSOR_ARROW_NW ||
                        GameManager_SelectedUnit->cursor == CURSOR_HIDDEN) {
                        if (GameManager_IsValidDisableTarget(GameManager_SelectedUnit.Get(), target)) {
                            return CURSOR_DISABLE;
                        }
                    }

                    if (GameManager_SelectedUnit->cursor == CURSOR_ARROW_W ||
                        GameManager_SelectedUnit->cursor == CURSOR_HIDDEN) {
                        if (GameManager_IsValidStealTarget(GameManager_SelectedUnit.Get(), target)) {
                            return CURSOR_STEAL;
                        }
                    }
                }
            }

            if (GameManager_SelectedUnit->weapon != 2) {
                return CURSOR_UNIT_NO_GO;
            }

            if (GameManager_SelectedUnit->ammo == 0 && GameManager_SelectedUnit->GetUnitList() == nullptr) {
                return CURSOR_UNIT_NO_GO;
            }

            {
                int32_t result;

                if (Access_IsWithinAttackRange(GameManager_SelectedUnit.Get(), grid_x, grid_y,
                                               GameManager_SelectedUnit->GetBaseValues()->GetAttribute(ATTRIB_RANGE))) {
                    if (GameManager_SelectedUnit->ammo > 0) {
                        result = CURSOR_ENEMY;

                    } else {
                        result = CURSOR_UNIT_NO_GO;
                    }

                } else if (GameManager_SelectedUnit->flags & STATIONARY) {
                    result = CURSOR_UNIT_NO_GO;

                } else {
                    result = CURSOR_FAR_TARGET;
                }

                if (result != CURSOR_UNIT_NO_GO) {
                    Cursor_DrawAttackPowerCursor(GameManager_SelectedUnit.Get(), target, result);
                }

                return result;
            }

        } else {
            return CURSOR_UNIT_NO_GO;
        }
    }
}

void GameManager_UnitSelectOther(UnitInfo* unit1, UnitInfo* unit2, int32_t grid_x, int32_t grid_y) {
    if (unit1 != unit2) {
        GameManager_DeinitPopupButtons(false);
        GameManager_UpdateDrawBounds();
        GameManager_MenuUnitSelect(unit2);

    } else {
        GameManager_SelectCellUnit(unit1, grid_x, grid_y);
    }
}

void GameManager_UnitSelect(UnitInfo* unit) {
    GameManager_DeinitPopupButtons(false);
    GameManager_UpdateDrawBounds();
    GameManager_MenuUnitSelect(unit);

    SDL_assert(unit != nullptr);

    if (unit->team == GameManager_ActiveTurnTeam &&
        UnitsManager_TeamInfo[GameManager_ActiveTurnTeam].team_type == TEAM_TYPE_PLAYER) {
        if (unit->flags & STATIONARY) {
            GameManager_InitPopupButtons(unit);
        }

        GameManager_DrawUnitStatusMessage(unit);
        GameManager_PlayUnitStatusVoice(unit);
    }
}

/* Selects the unit of the cell that a click selects after the selected unit.
 */
void GameManager_SelectCellUnit(UnitInfo* selected, int32_t grid_x, int32_t grid_y) {
    UnitInfo* unit = Access_GetCellSelection(selected, grid_x, grid_y, GameManager_PlayerTeam);

    if (unit && unit != selected) {
        GameManager_UnitSelect(unit);
    }
}

void GameManager_ClickUnit(UnitInfo* unit1, UnitInfo* unit2, int32_t grid_x, int32_t grid_y) {
    if (unit1 == unit2) {
        unit1->ClearUnitList();
        GameManager_DrawUnitStatusMessage(unit1);

        if (GameManager_PopupButtons.popup_count) {
            GameManager_DeinitPopupButtons(false);

        } else if (GameManager_InitPopupButtons(unit1)) {
            return;
        }
    }

    unit2 = Access_GetCellSelection(unit1, grid_x, grid_y, GameManager_PlayerTeam);

    if (unit2 && unit2 != unit1) {
        /* another team's group is not the player's to break up */
        if (unit2->team == GameManager_PlayerTeam) {
            unit2->ClearUnitList();
        }

        GameManager_UnitSelect(unit2);
    }
}

bool GameManager_UpdateSelection(UnitInfo* unit1, UnitInfo* unit2, int32_t grid_x, int32_t grid_y) {
    bool result;

    if (unit2 && unit2->team != GameManager_PlayerTeam) {
        GameManager_UnitSelectOther(unit1, unit2, grid_x, grid_y);

        result = false;

    } else if (GameManager_IsPlayerTurn()) {
        if (GameManager_IsShiftKeyPressed && unit1 && unit2) {
            if (unit2->team == GameManager_PlayerTeam && !unit2->IsDisabled() &&
                unit1->team == GameManager_PlayerTeam && !unit1->IsDisabled()) {
                if (unit2->GetFirstFromUnitList() == unit1) {
                    unit2->ClearUnitList();

                } else if (unit1 != unit2 && (unit1->flags & (MOBILE_AIR_UNIT | MOBILE_SEA_UNIT | MOBILE_LAND_UNIT)) &&
                           (unit2->flags & (MOBILE_AIR_UNIT | MOBILE_SEA_UNIT | MOBILE_LAND_UNIT)) &&
                           unit1->GetOrderState() == ORDER_STATE_EXECUTING_ORDER &&
                           unit2->GetOrderState() == ORDER_STATE_EXECUTING_ORDER) {
                    SmartList<UnitInfo>* units = unit1->GetUnitList();

                    if (!units || units->GetCount() < 10) {
                        unit2->ClearUnitList();
                        unit2->AssignUnitList(unit1);

                        Access_UpdateMultiSelection(unit1);
                    }
                }

                GameManager_UpdateDrawBounds();

                result = false;

            } else {
                result = false;
            }

        } else {
            result = true;
        }

    } else {
        GameManager_SelectCellUnit(unit1, grid_x, grid_y);

        result = false;
    }

    return result;
}

void GameManager_SetGridOffset(int32_t grid_x_offset, int32_t grid_y_offset) {
    if (!ResourceManager_GetSettings()->GetNumericValue("click_scroll") ||
        (GameManager_MouseButtons & MOUSE_PRESS_LEFT) || GameManager_RenderState == 2) {
        GameManager_GridOffset.x = grid_x_offset;
        GameManager_GridOffset.y = grid_y_offset;
    }
}

void GameManager_ProcessInput() {
    WindowInfo* window;
    uint8_t window_index;
    uint8_t window_cursor;

    GameManager_ProcessKey();

    if (GameManager_ArrowKeyFlags) {
        Point position_change(0, 0);

        if (GameManager_ArrowKeyFlags & 1) {
            if (input_is_up_arrow_pressed()) {
                position_change.y = -1;
            } else {
                GameManager_ArrowKeyFlags ^= 1;
            }
        }

        if (GameManager_ArrowKeyFlags & 2) {
            if (input_is_down_arrow_pressed()) {
                position_change.y = 1;
            } else {
                GameManager_ArrowKeyFlags ^= 2;
            }
        }

        if (GameManager_ArrowKeyFlags & 4) {
            if (input_is_left_arrow_pressed()) {
                position_change.x = -1;
            } else {
                GameManager_ArrowKeyFlags ^= 4;
            }
        }

        if (GameManager_ArrowKeyFlags & 8) {
            if (input_is_right_arrow_pressed()) {
                position_change.x = 1;
            } else {
                GameManager_ArrowKeyFlags ^= 8;
            }
        }

        GameManager_GridOffset.x = position_change.x;
        GameManager_GridOffset.y = position_change.y;
    }

    if (GameManager_IsMainMenuEnabled) {
        int32_t wheel_delta_x;
        int32_t wheel_delta_y;

        mouse_get_wheel_delta(&wheel_delta_x, &wheel_delta_y);

        if (wheel_delta_y != 0) {
            GameManager_UpdateMainMapView(MAP_VIEW_ZOOM, Gfx_ZoomLevel + wheel_delta_y, 0, false);
        }
    }

    {
        MouseEvent mouse_event;

        if (MouseEvent::PopFront(mouse_event)) {
            GameManager_MouseButtons = mouse_event.buttons;
            GameManager_MouseX = mouse_event.point.x;
            GameManager_MouseY = mouse_event.point.y;

        } else {
            GameManager_MouseButtons = 0;
            mouse_get_position(&GameManager_MouseX, &GameManager_MouseY);
        }
    }

    for (window_index = WINDOW_POPUP_BUTTONS; window_index < WINDOW_COUNT; ++window_index) {
        window = WindowManager_GetWindow(window_index);

        if (GameManager_MouseX >= window->window.ulx && GameManager_MouseY >= window->window.uly &&
            GameManager_MouseX <= window->window.lrx && GameManager_MouseY <= window->window.lry) {
            break;
        }
    }

    if (window_index == WINDOW_MESSAGE_BOX) {
        window_index = WINDOW_MAIN_MAP;
    }

    if (GameManager_GameState == GAME_STATE_7_SITE_SELECT && window_index != WINDOW_MAIN_MAP) {
        if (window_index < WINDOW_SCROLL_UP_WINDOW || window_index > WINDOW_SCROLL_UP_LEFT_WINDOW) {
            window_index = WINDOW_MAIN_WINDOW;
        }
    }

    window_cursor = Cursor_GetDefaultWindowCursor(window_index);

    if (window_index == WINDOW_MAIN_MAP) {
        int32_t grid_x;
        int32_t grid_y;

        window = WindowManager_GetWindow(WINDOW_MAIN_MAP);

        grid_x = ((((GameManager_MouseX - window->window.ulx) * Gfx_MapScalingFactor) / GFX_SCALE_DENOMINATOR) +
                  GameManager_MapWindowDrawBounds.ulx) /
                 GFX_MAP_TILE_SIZE;

        grid_y = ((((GameManager_MouseY - window->window.uly) * Gfx_MapScalingFactor) / GFX_SCALE_DENOMINATOR) +
                  GameManager_MapWindowDrawBounds.uly) /
                 GFX_MAP_TILE_SIZE;

        window_cursor = GameManager_GetWindowCursor(grid_x, grid_y);
    }

    Cursor_SetCursor(window_cursor);

    if (GameManager_MouseButtons & (MOUSE_PRESS_LEFT | MOUSE_PRESS_RIGHT)) {
        GameManager_ActiveWindow = window_index;

        if (window_index == WINDOW_MAIN_MAP) {
            window = WindowManager_GetWindow(WINDOW_MAIN_MAP);

            GameManager_MousePosition2.x = GameManager_MouseX;
            GameManager_MousePosition2.y = GameManager_MouseY;

            GameManager_ScaledMousePosition.x =
                (((GameManager_MouseX - window->window.ulx) * Gfx_MapScalingFactor) / GFX_SCALE_DENOMINATOR) +
                GameManager_MapWindowDrawBounds.ulx;

            GameManager_ScaledMousePosition.y =
                (((GameManager_MouseY - window->window.uly) * Gfx_MapScalingFactor) / GFX_SCALE_DENOMINATOR) +
                GameManager_MapWindowDrawBounds.uly;

            GameManager_MultiSelectBounds.ulx = GameManager_ScaledMousePosition.x;
            GameManager_MultiSelectBounds.lrx = GameManager_ScaledMousePosition.x;
            GameManager_MultiSelectBounds.uly = GameManager_ScaledMousePosition.y;
            GameManager_MultiSelectBounds.lry = GameManager_ScaledMousePosition.y;

            GameManager_RenderState = 1;
        }
    }

    if (!GameManager_MouseButtons && (mouse_get_buttons() & MOUSE_LONG_PRESS_LEFT)) {
        GameManager_MouseButtons |= MOUSE_PRESS_LEFT;
    }

    if (GameManager_MouseButtons && GameManager_ActiveWindow != window_index) {
        if (GameManager_ActiveWindow == WINDOW_MINIMAP) {
            window_index = WINDOW_MINIMAP;

        } else if ((GameManager_ActiveWindow < WINDOW_SCROLL_UP_WINDOW ||
                    GameManager_ActiveWindow > WINDOW_SCROLL_UP_LEFT_WINDOW || window_index < WINDOW_SCROLL_UP_WINDOW ||
                    window_index > WINDOW_SCROLL_UP_LEFT_WINDOW) &&
                   (GameManager_RenderState == 0 ||
                    (GameManager_MouseButtons & (MOUSE_PRESS_LEFT | MOUSE_PRESS_RIGHT)))) {
            GameManager_MouseButtons = 0;
        }
    }

    if (GameManager_MouseButtons & (MOUSE_RELEASE_LEFT | MOUSE_RELEASE_RIGHT)) {
        GameManager_ActiveWindow = WINDOW_MAIN_WINDOW;

        if (GameManager_RenderState) {
            if (GameManager_RenderState == 2) {
                Access_MultiSelect(&*GameManager_SelectedUnit, &GameManager_MultiSelectBounds);
                GameManager_UpdateDrawBounds();
            }

            GameManager_RenderState = 0;
            GameManager_RenderEnable = false;
        }
    }

    switch (window_index) {
        case WINDOW_SCROLL_UP_WINDOW: {
            GameManager_SetGridOffset(0, -1);
        } break;

        case WINDOW_SCROLL_UP_RIGHT_WINDOW:
        case WINDOW_SCROLL_RIGHT_UP_WINDOW: {
            GameManager_SetGridOffset(1, -1);
        } break;

        case WINDOW_SCROLL_RIGHT_WINDOW: {
            GameManager_SetGridOffset(1, 0);
        } break;

        case WINDOW_SCROLL_RIGHT_DOWN_WINDOW:
        case WINDOW_SCROLL_DOWN_RIGHT_WINDOW: {
            GameManager_SetGridOffset(1, 1);
        } break;

        case WINDOW_SCROLL_DOWN_WINDOW: {
            GameManager_SetGridOffset(0, 1);
        } break;

        case WINDOW_SCROLL_DOWN_LEFT_WINDOW:
        case WINDOW_SCROLL_LEFT_DOWN_WINDOW: {
            GameManager_SetGridOffset(-1, 1);
        } break;

        case WINDOW_SCROLL_LEFT_WINDOW: {
            GameManager_SetGridOffset(-1, 0);
        } break;

        case WINDOW_SCROLL_LEFT_UP_WINDOW:
        case WINDOW_SCROLL_UP_LEFT_WINDOW: {
            GameManager_SetGridOffset(-1, -1);
        } break;
    }

    if (window_index == WINDOW_MAIN_MAP) {
        if (GameManager_MousePosition.x != GameManager_LastMousePosition.x ||
            GameManager_MousePosition.y != GameManager_LastMousePosition.y) {
            if (GameManager_MousePosition.x < ResourceManager_MapSize.x &&
                GameManager_MousePosition.y < ResourceManager_MapSize.y) {
                GameManager_DrawMouseCoordinates(GameManager_MousePosition.x + 1, GameManager_MousePosition.y + 1);
                GameManager_IsActiveMapPositionDisplay = true;

            } else {
                GameManager_DrawDisplayPanel(MENU_DISPLAY_CONTROL_COORDINATES, " ", 0xA2, 21);
                GameManager_IsActiveMapPositionDisplay = false;
            }

            if (QuickBuild_MenuActive) {
                UnitsManager_MoveUnit(&*QuickBuild_PreviewUnit, GameManager_MousePosition.x,
                                      GameManager_MousePosition.y);
                QuickBuild_UpdateAmphibiousUnitImageBase(&*QuickBuild_PreviewUnit, GameManager_MousePosition);
            }

            GameManager_LastMousePosition.x = GameManager_MousePosition.x;
            GameManager_LastMousePosition.y = GameManager_MousePosition.y;
        }

    } else if (window_index == WINDOW_MINIMAP) {
        Point minimap_position = GameManager_GetMinimapPosition();

        if (minimap_position.x != -1 && minimap_position.y != -1) {
            if (minimap_position.x != GameManager_LastMinimapPosition.x ||
                minimap_position.y != GameManager_LastMinimapPosition.y) {
                if (minimap_position.x < ResourceManager_MapSize.x && minimap_position.y < ResourceManager_MapSize.y) {
                    GameManager_DrawMouseCoordinates(minimap_position.x + 1, minimap_position.y + 1);
                    GameManager_IsActiveMapPositionDisplay = true;

                } else {
                    GameManager_DrawDisplayPanel(MENU_DISPLAY_CONTROL_COORDINATES, " ", 0xA2, 21);
                    GameManager_IsActiveMapPositionDisplay = false;
                }

                GameManager_LastMinimapPosition.x = minimap_position.x;
                GameManager_LastMinimapPosition.y = minimap_position.y;
            }

        } else {
            if (GameManager_IsActiveMapPositionDisplay) {
                GameManager_DrawDisplayPanel(MENU_DISPLAY_CONTROL_COORDINATES, " ", 0xA2, 21);
                GameManager_IsActiveMapPositionDisplay = false;
            }
        }

    } else {
        if (GameManager_IsActiveMapPositionDisplay) {
            GameManager_DrawDisplayPanel(MENU_DISPLAY_CONTROL_COORDINATES, " ", 0xA2, 21);
            GameManager_IsActiveMapPositionDisplay = false;

            GameManager_LastMousePosition.x = -1;
            GameManager_LastMousePosition.y = -1;
        }
    }

    if (GameManager_MouseButtons) {
        window = WindowManager_GetWindow(window_index);

        switch (window_index) {
            case WINDOW_POPUP_BUTTONS: {
            } break;

            case WINDOW_MESSAGE_BOX: {
                if (GameManager_MouseButtons & MOUSE_RELEASE_LEFT) {
                    MessageManager_ClearMessageBox();
                }
            } break;

            case WINDOW_CORNER_FLIC: {
                if (GameManager_MouseButtons & MOUSE_RELEASE_LEFT) {
                    if (window->window.uly + 14 <= GameManager_MouseY) {
                        GameManager_PlayFlic = !GameManager_PlayFlic;
                    }
                }
            } break;

            case WINDOW_ZOOM_PLUS_BUTTON: {
                if (GameManager_MouseButtons & MOUSE_RELEASE_LEFT) {
                    GameManager_UpdateMainMapView(MAP_VIEW_ZOOM, Gfx_ZoomLevel + 10, 0, false);
                }
            } break;

            case WINDOW_ZOOM_SLIDER_BUTTON: {
                if (GameManager_MouseButtons & MOUSE_PRESS_LEFT) {
                    int32_t slider_offset;

                    window = WindowManager_GetWindow(WINDOW_ZOOM_SLIDER_BUTTON);

                    GameManager_MouseX -= window->window.ulx + 14;

                    slider_offset = window->window.lrx - window->window.ulx - 30;

                    if (GameManager_MouseX < 0) {
                        GameManager_MouseX = 0;
                    }

                    if (slider_offset < GameManager_MouseX) {
                        GameManager_MouseX = slider_offset;
                    }

                    slider_offset = 64 - ((GameManager_MouseX * 60) / slider_offset);

                    GameManager_UpdateMainMapView(MAP_VIEW_ZOOM, slider_offset, 0, 0);
                }
            } break;

            case WINDOW_ZOOM_MINUS_BUTTON: {
                if (GameManager_MouseButtons & MOUSE_RELEASE_LEFT) {
                    GameManager_UpdateMainMapView(MAP_VIEW_ZOOM, Gfx_ZoomLevel - 10, 0, false);
                }
            } break;

            case WINDOW_MINIMAP: {
                Point minimap_position = GameManager_GetMinimapPosition();

                if (minimap_position.x != -1 && minimap_position.y != -1) {
                    if (GameManager_MouseButtons & (MOUSE_PRESS_LEFT | MOUSE_RELEASE_LEFT)) {
                        GameManager_UpdateMainMapView(MAP_VIEW_CENTER, minimap_position.x, minimap_position.y);

                    } else if (GameManager_MouseButtons & MOUSE_RELEASE_RIGHT) {
                        uint8_t cursor;

                        cursor = GameManager_GetWindowCursor(minimap_position.x, minimap_position.y);

                        if (cursor == CURSOR_UNIT_GO || cursor == CURSOR_WAY) {
                            if (GameManager_SelectedUnit->GetOrderState() != ORDER_STATE_UNIT_READY) {
                                GameManager_SetUnitOrder(
                                    ORDER_MOVE, cursor == CURSOR_UNIT_GO ? ORDER_STATE_INIT : ORDER_STATE_MOVE_INIT,
                                    &*GameManager_SelectedUnit, minimap_position.x, minimap_position.y);
                            }
                        }
                    }
                }

            } break;

            case WINDOW_MAIN_MAP: {
                if (!(GameManager_MouseButtons & (MOUSE_PRESS_LEFT | MOUSE_PRESS_RIGHT))) {
                    if (GameManager_MousePosition.x < ResourceManager_MapSize.x &&
                        GameManager_MousePosition.y < ResourceManager_MapSize.y) {
                        // Don't play sound yet if QuickBuild is active - sound will be played based on success/failure
                        if (!QuickBuild_MenuActive) {
                            ResourceManager_GetSoundManager().PlaySfx(KCARG0);
                        }

                        if (MessageManager_MessageBox_IsActive) {
                            MessageManager_ClearMessageBox();
                        }

                        if (GameManager_GameState == GAME_STATE_7_SITE_SELECT) {
                            UnitsManager_TeamMissionSupplies[GameManager_ActiveTurnTeam].starting_position =
                                GameManager_MousePosition;
                            UnitsManager_TeamInfo[GameManager_ActiveTurnTeam].camera_position =
                                GameManager_MousePosition;
                            UnitsManager_TeamInfo[GameManager_ActiveTurnTeam].zoom_level = 64;

                            if (Cursor_GetCursor() == CURSOR_UNIT_GO) {
                                GameManager_GameState = GAME_STATE_13_SITE_SELECTED;
                                ResourceManager_GetSoundManager().PlaySfx(NDONE0);

                            } else {
                                ResourceManager_GetSoundManager().PlaySfx(NCANC0);
                            }

                        } else {
                            UnitInfo* unit =
                                Access_GetCellTeamUnit(GameManager_SelectedUnit.Get(), GameManager_MousePosition.x,
                                                       GameManager_MousePosition.y, GameManager_PlayerTeam);

                            if (QuickBuild_MenuActive) {
                                QuickBuild_ProcessClick(unit, GameManager_MousePosition, GameManager_MouseButtons,
                                                        GameManager_PlayerTeam);

                            } else {
                                UnitInfo* unit2 =
                                    Access_GetEnemyUnit(GameManager_PlayerTeam, GameManager_MousePosition.x,
                                                        GameManager_MousePosition.y, SELECTABLE);

                                if (GameManager_MouseButtons & MOUSE_RELEASE_RIGHT) {
                                    GameManager_ManagePlayerAction();

                                    if (GameManager_SelectedUnit != nullptr &&
                                        (GameManager_SelectedUnit == unit || GameManager_SelectedUnit == unit2)) {
                                        UnitStats_Menu(&*GameManager_SelectedUnit);

                                    } else if (unit && (!(unit->flags & GROUND_COVER) || !unit2)) {
                                        GameManager_UnitSelect(unit);

                                    } else if (unit2) {
                                        if (GameManager_DisplayButtonLock) {
                                            if (GameManager_LockedUnits.Remove(*unit2)) {
                                                GameManager_UpdateDrawBounds();
                                            }

                                            GameManager_LockedUnits.PushBack(*unit2);
                                        }

                                        GameManager_UnitSelectOther(&*GameManager_SelectedUnit, unit2,
                                                                    GameManager_MousePosition.x,
                                                                    GameManager_MousePosition.y);

                                    } else if (GameManager_SelectedUnit != nullptr) {
                                        GameManager_SelectedUnit->targeting_mode = 0;
                                        GameManager_SelectedUnit->enter_mode = 0;
                                        GameManager_SelectedUnit->cursor = CURSOR_HIDDEN;

                                        GameManager_UpdateInfoDisplay(&*GameManager_SelectedUnit);
                                    }

                                } else {
                                    switch (Cursor_GetCursor()) {
                                        case CURSOR_REPAIR: {
                                            if (GameManager_UpdateSelection(
                                                    &*GameManager_SelectedUnit, GameManager_Unit,
                                                    GameManager_MousePosition.x, GameManager_MousePosition.y)) {
                                                GameManager_RepairUnit(&*GameManager_SelectedUnit, GameManager_Unit);
                                            }
                                        } break;

                                        case CURSOR_TRANSFER: {
                                            if (GameManager_UpdateSelection(
                                                    &*GameManager_SelectedUnit, GameManager_Unit,
                                                    GameManager_MousePosition.x, GameManager_MousePosition.y)) {
                                                GameManager_TransferCargo(&*GameManager_SelectedUnit, GameManager_Unit);
                                            }
                                        } break;

                                        case CURSOR_FUEL: {
                                        } break;

                                        case CURSOR_RELOAD: {
                                            if (GameManager_UpdateSelection(
                                                    &*GameManager_SelectedUnit, GameManager_Unit,
                                                    GameManager_MousePosition.x, GameManager_MousePosition.y)) {
                                                GameManager_ReloadUnit(&*GameManager_SelectedUnit, GameManager_Unit);
                                            }
                                        } break;

                                        case CURSOR_LOAD: {
                                            if (GameManager_UpdateSelection(
                                                    &*GameManager_SelectedUnit, GameManager_Unit,
                                                    GameManager_MousePosition.x, GameManager_MousePosition.y)) {
                                                if (GameManager_SelectedUnit->storage <
                                                    GameManager_SelectedUnit->GetBaseValues()->GetAttribute(
                                                        ATTRIB_STORAGE)) {
                                                    if (GameManager_SelectedUnit->GetUnitType() == AIRTRANS) {
                                                        GameManager_SetUnitOrder(
                                                            ORDER_MOVE, ORDER_STATE_INIT, &*GameManager_SelectedUnit,
                                                            GameManager_MousePosition.x, GameManager_MousePosition.y,
                                                            {.parent = GameManager_Unit});

                                                    } else if (GameManager_SelectedUnit->grid_x ==
                                                                   GameManager_Unit->grid_x &&
                                                               GameManager_SelectedUnit->grid_y ==
                                                                   GameManager_Unit->grid_y &&
                                                               GameManager_Unit->GetOrderState() ==
                                                                   ORDER_STATE_EXECUTING_ORDER) {
                                                        UnitsManager_SetNewOrder(
                                                            GameManager_Unit, ORDER_REQUEST_COMMAND, ORDER_LAND,
                                                            ORDER_STATE_INIT, {.parent = &*GameManager_SelectedUnit});

                                                    } else {
                                                        GameManager_SetUnitOrder(ORDER_MOVE_TO_UNIT, ORDER_STATE_INIT,
                                                                                 GameManager_Unit,
                                                                                 GameManager_SelectedUnit->grid_x,
                                                                                 GameManager_SelectedUnit->grid_y);
                                                    }
                                                }
                                            }
                                        } break;

                                        case CURSOR_FRIEND: {
                                            if (GameManager_UpdateSelection(&*GameManager_SelectedUnit, unit,
                                                                            GameManager_MousePosition.x,
                                                                            GameManager_MousePosition.y)) {
                                                GameManager_ClickUnit(&*GameManager_SelectedUnit, unit,
                                                                      GameManager_MousePosition.x,
                                                                      GameManager_MousePosition.y);
                                            }
                                        } break;

                                        case CURSOR_ENEMY: {
                                            GameManager_SetUnitOrder(ORDER_MOVE_TO_ATTACK, ORDER_STATE_EXECUTING_ORDER,
                                                                     &*GameManager_SelectedUnit,
                                                                     GameManager_MousePosition.x,
                                                                     GameManager_MousePosition.y);
                                        } break;

                                        case CURSOR_FAR_TARGET: {
                                            GameManager_SetUnitOrder(
                                                ORDER_MOVE_TO_ATTACK, ORDER_STATE_INIT, &*GameManager_SelectedUnit,
                                                GameManager_MousePosition.x, GameManager_MousePosition.y);
                                        } break;

                                        case CURSOR_UNIT_GO:
                                        case CURSOR_WAY: {
                                            if (GameManager_SelectedUnit != nullptr) {
                                                if (GameManager_SelectedUnit->enter_mode) {
                                                    GameManager_SetUnitOrder(ORDER_MOVE_TO_UNIT, ORDER_STATE_INIT,
                                                                             &*GameManager_SelectedUnit, unit->grid_x,
                                                                             unit->grid_y);
                                                    GameManager_SelectedUnit->enter_mode = false;

                                                } else if (GameManager_SelectedUnit->GetOrderState() ==
                                                           ORDER_STATE_UNIT_READY) {
                                                    GameManager_DeinitPopupButtons(false);
                                                    GameManager_UpdateDrawBounds();

                                                    UnitsManager_SetNewOrder(&*GameManager_SelectedUnit,
                                                                             ORDER_REQUEST_COMMAND, ORDER_ACTIVATE,
                                                                             ORDER_STATE_IN_TRANSITION,
                                                                             {.move_to = GameManager_MousePosition});

                                                } else {
                                                    GameManager_SetUnitOrder(
                                                        ORDER_MOVE,
                                                        Cursor_GetCursor() == CURSOR_UNIT_GO ? ORDER_STATE_INIT
                                                                                             : ORDER_STATE_MOVE_INIT,
                                                        &*GameManager_SelectedUnit, GameManager_MousePosition.x,
                                                        GameManager_MousePosition.y);
                                                }
                                            }
                                        } break;

                                        case CURSOR_UNIT_NO_GO: {
                                            GameManager_ManagePlayerAction();

                                            if (GameManager_SelectedUnit != nullptr) {
                                                GameManager_SelectedUnit->enter_mode = false;
                                                GameManager_SelectedUnit->targeting_mode = false;
                                            }

                                            UnitInfo* cell_unit = Access_GetCellSelection(
                                                GameManager_SelectedUnit.Get(), GameManager_MousePosition.x,
                                                GameManager_MousePosition.y, GameManager_PlayerTeam);

                                            if (cell_unit && cell_unit->team == GameManager_PlayerTeam) {
                                                GameManager_UnitSelect(cell_unit);

                                            } else if (unit2 && GameManager_DisplayButtonLock) {
                                                if (GameManager_LockedUnits.Remove(*unit2)) {
                                                    GameManager_UpdateDrawBounds();

                                                } else {
                                                    GameManager_LockedUnits.PushBack(*unit2);
                                                }

                                            } else if (cell_unit && GameManager_SelectedUnit != cell_unit) {
                                                GameManager_UnitSelect(cell_unit);
                                            }
                                        } break;

                                        case CURSOR_GROUP: {
                                        } break;

                                        case CURSOR_ACTIVATE: {
                                            if (GameManager_IsActivationAdmitted(&*GameManager_SelectedUnit)) {
                                                UnitInfo* parent = GameManager_SelectedUnit->GetParent();

                                                UnitsManager_SetNewOrder(parent, ORDER_REQUEST_COMMAND, ORDER_ACTIVATE,
                                                                         ORDER_STATE_EXECUTING_ORDER,
                                                                         {.parent = &*GameManager_SelectedUnit,
                                                                          .move_to = GameManager_MousePosition});
                                            }
                                        } break;

                                        case CURSOR_MAP2: {
                                            GameManager_PathBuild(&*GameManager_SelectedUnit);
                                        } break;

                                        case CURSOR_STEAL: {
                                            GameManager_StealUnit(&*GameManager_SelectedUnit, unit2);
                                        } break;

                                        case CURSOR_DISABLE: {
                                            GameManager_DisableUnit(&*GameManager_SelectedUnit, unit2);
                                        } break;
                                    }
                                }
                            }
                        }
                    }
                }
            } break;

            default: {
                GameManager_DeinitPopupButtons(false);
            } break;
        }
    }
}

void GameManager_MenuDeleteFlic() {
    if (GameManager_Flic.flc) {
        flicsmgr_delete(GameManager_Flic.flc);
        SDL_free(GameManager_Flic.flc);
        GameManager_Flic.flc = nullptr;
    }

    delete[] GameManager_Flic.sw.buffer;

    GameManager_Flic.sw.id = -1;
    GameManager_Flic.sw.buffer = nullptr;

    GameManager_Flic.dw.id = -1;
    GameManager_Flic.dw.buffer = nullptr;
}

void GameManager_MenuCreateFlic(ResourceID unit_type, int32_t ulx, int32_t uly) {
    WindowInfo* main_window = WindowManager_GetWindow(WINDOW_MAIN_WINDOW);
    WindowInfo* flic_window = WindowManager_GetWindow(WINDOW_CORNER_FLIC);
    const Unit& base_unit = ResourceManager_GetUnit(unit_type);

    GameManager_MenuDeleteFlic();

    GameManager_Flic.sw.id = -1;
    GameManager_Flic.sw.width = FLICSMGR_FLIC_SIZE;
    GameManager_Flic.sw.buffer = new (std::nothrow) uint8_t[FLICSMGR_FLIC_SIZE * FLICSMGR_FLIC_SIZE];
    GameManager_Flic.sw.window.ulx = 0;
    GameManager_Flic.sw.window.uly = 0;
    GameManager_Flic.sw.window.lrx = FLICSMGR_FLIC_SIZE - 1;
    GameManager_Flic.sw.window.lry = FLICSMGR_FLIC_SIZE - 1;

    GameManager_Flic.dw.id = main_window->id;
    GameManager_Flic.dw.width = main_window->width;
    GameManager_Flic.dw.buffer = main_window->buffer;
    GameManager_Flic.dw.window = flic_window->window;

    GameManager_Flic.flc =
        flicsmgr_construct(base_unit.GetFlicsAnimation(), &GameManager_Flic.sw, GameManager_Flic.sw.width, 0, 0, 2, 0);

    const int32_t font_id = Text_GetFont();
    Text_SetFont(GNW_TEXT_FONT_2);

    GameManager_Flic.text_height = Text_GetHeight() * (unit_type == COMMANDO ? 3 : 2) + 1;

    Text_SetFont(font_id);

    GameManager_DrawFlic(&GameManager_Flic.dw.window);
}

void GameManager_DrawFlic(Rect* bounds) {
    const int32_t local_width = GameManager_Flic.dw.window.lrx - GameManager_Flic.dw.window.ulx + 1;
    const int32_t local_height = GameManager_Flic.dw.window.lry - GameManager_Flic.dw.window.uly + 1;
    const int32_t local_offset_y = bounds->uly - GameManager_Flic.dw.window.uly;
    uint8_t* const local_buffer = new (std::nothrow) uint8_t[local_width * local_height];

    cscale(GameManager_Flic.sw.buffer, FLICSMGR_FLIC_SIZE, FLICSMGR_FLIC_SIZE, FLICSMGR_FLIC_SIZE, local_buffer,
           local_width, local_height, local_width);

    buf_to_buf(&local_buffer[local_width * local_offset_y], local_width, local_height - local_offset_y, local_width,
               &GameManager_Flic.dw.buffer[GameManager_Flic.dw.width * bounds->uly + bounds->ulx],
               GameManager_Flic.dw.width);

    delete[] local_buffer;

    win_draw_rect(GameManager_Flic.dw.id, bounds);
}

void GameManager_AdvanceFlic() {
    if (GameManager_Flic.flc && GameManager_PlayFlic && ResourceManager_GetSettings()->GetNumericValue("effects")) {
        uint64_t time_stamp = timer_get();

        if ((time_stamp - GameManager_FlicFrameTimeStamp) >= TIMER_FPS_TO_MS(15)) {
            GameManager_FlicFrameTimeStamp = time_stamp;

            // the original design assumes that animated FLICs do not redraw the top text rows
            GameManager_PlayFlic = flicsmgr_advance_animation(GameManager_Flic.flc);

            Rect bounds = GameManager_Flic.dw.window;
            bounds.uly += GameManager_Flic.text_height;

            GameManager_DrawFlic(&bounds);
        }
    }
}

void GameManager_DrawCircle(UnitInfo* unit, WindowInfo* window, int32_t radius, int32_t color) {
    if (!unit->IsDisabled()) {
        int32_t unit_size;

        if (unit->flags & BUILDING) {
            unit_size = GFX_MAP_TILE_SIZE;

        } else {
            unit_size = GFX_MAP_TILE_SIZE / 2;
        }

        GameManager_DrawRing(window, (unit->grid_x * GFX_MAP_TILE_SIZE) + unit_size,
                             (unit->grid_y * GFX_MAP_TILE_SIZE) + unit_size, radius, color);
    }
}

/* a ring with a radius in cells around a point of the map in pixels */
void GameManager_DrawRing(WindowInfo* window, int32_t center_x, int32_t center_y, int32_t radius, int32_t color) {
    if (radius > 0) {
        Rect bounds;
        int32_t scaled_radius;

        radius *= GFX_MAP_TILE_SIZE;
        scaled_radius = (radius * GFX_SCALE_DENOMINATOR) / Gfx_MapScalingFactor;

        if (color == COLOR_YELLOW) {
            ++scaled_radius;
        }

        Gfx_RenderCircle(window->buffer, WindowManager_WindowWidth, WindowManager_MapWidth, WindowManager_MapHeight,
                         (center_x * GFX_SCALE_DENOMINATOR) / Gfx_MapScalingFactor - Gfx_MapWindowUlx,
                         (center_y * GFX_SCALE_DENOMINATOR) / Gfx_MapScalingFactor - Gfx_MapWindowUly, scaled_radius,
                         color);

        radius = (scaled_radius * Gfx_MapScalingFactor) / GFX_SCALE_DENOMINATOR;

        bounds.ulx = center_x - radius - 1;
        bounds.uly = center_y - radius - 1;
        bounds.lrx = center_x + radius + 1;
        bounds.lry = center_y + radius + 1;

        GameManager_AddDrawBounds(&bounds);
    }
}

void GameManager_MarkRangeIndicatorsDirty(UnitInfo* unit) {
    if (unit != nullptr && (GameManager_DisplayButtonRange || GameManager_DisplayButtonScan)) {
        SmartPointer<UnitValues> unit_values(unit->GetBaseValues());
        int32_t max_radius = 0;
        int32_t unit_size;
        Rect bounds;

        if (GameManager_DisplayButtonRange) {
            max_radius = std::max(max_radius, unit_values->GetAttribute(ATTRIB_RANGE));
        }

        if (GameManager_DisplayButtonScan) {
            max_radius = std::max(max_radius, unit_values->GetAttribute(ATTRIB_SCAN));
        }

        if (max_radius > 0) {
            int32_t radius = max_radius * GFX_MAP_TILE_SIZE;
            int32_t scaled_radius = (radius * GFX_SCALE_DENOMINATOR) / Gfx_MapScalingFactor;

            ++scaled_radius;

            if (unit->flags & BUILDING) {
                unit_size = GFX_MAP_TILE_SIZE;

            } else {
                unit_size = GFX_MAP_TILE_SIZE / 2;
            }

            bounds.ulx = (unit->grid_x * GFX_MAP_TILE_SIZE) + unit_size;
            bounds.uly = (unit->grid_y * GFX_MAP_TILE_SIZE) + unit_size;

            radius = (scaled_radius * Gfx_MapScalingFactor) / GFX_SCALE_DENOMINATOR;

            bounds.lrx = bounds.ulx + radius + 1;
            bounds.lry = bounds.uly + radius + 1;
            bounds.ulx -= radius + 1;
            bounds.uly -= radius + 1;

            GameManager_AddDrawBounds(&bounds);
        }
    }
}

void GameManager_MenuUnitSelect(UnitInfo* unit) {
    if (GameManager_DisplayControlsInitialized) {
        if (GameManager_SelectedUnit != nullptr && GameManager_SelectedUnit != unit) {
            GameManager_MarkRangeIndicatorsDirty(&*GameManager_SelectedUnit);
            GameManager_SelectedUnit->RefreshScreen();
            ResourceManager_GetSoundManager().PlaySfx(&*GameManager_SelectedUnit, Unit::SFX_TYPE_INVALID);
        }

        Gamemanager_FlicButton->Enable(unit && unit->team == GameManager_PlayerTeam);

        GameManager_CloseUnitNameField();

        if (unit) {
            WindowInfo* window;
            Unit::SfxType sound;

            unit->targeting_mode = 0;
            unit->enter_mode = 0;
            unit->cursor = 0;

            GameManager_IsSurveyorSelected = Access_IsSurveyorOverlayActive(unit);

            if (GameManager_PlayMode) {
                GameManager_MenuClickEndTurnButton(GameManager_GameState == GAME_STATE_8_IN_GAME);

            } else {
                GameManager_MenuClickEndTurnButton(UnitsManager_TeamInfo[GameManager_ActiveTurnTeam].team_type ==
                                                   TEAM_TYPE_PLAYER);
            }

            window = WindowManager_GetWindow(WINDOW_CORNER_FLIC);

            GameManager_MenuCreateFlic(unit->GetUnitType(), window->window.ulx, window->window.uly);

            Text_SetFont(GNW_TEXT_FONT_2);

            win_print(window->id, unit->GetDisplayName().c_str(), FLICSMGR_FLIC_SIZE, window->window.ulx,
                      window->window.uly, GNW_TEXT_REFRESH_WINDOW | GNW_TEXT_ALLOW_TRUNCATED | COLOR_GREEN);

            if (unit->GetUnitType() == COMMANDO) {
                const int32_t experience = unit->GetExperience();
                Message rank(0xea0b);

                if (experience > 10) {
                    rank = Message(0x1d69).AddInteger("experience", experience);

                } else if (experience > 5) {
                    rank = Message(0x13d9).AddInteger("experience", experience);

                } else if (experience > 2) {
                    rank = Message(0xabcf).AddInteger("experience", experience);

                } else if (experience > 0) {
                    rank = Message(0xb38a).AddInteger("experience", experience);
                }

                win_print(window->id, Text_Format(rank).c_str(), 128, window->window.ulx,
                          window->window.uly + Text_GetHeight() * 2,
                          GNW_TEXT_REFRESH_WINDOW | GNW_TEXT_ALLOW_TRUNCATED | COLOR_GREEN);
            }

            GameManager_UpdateInfoDisplay(unit);
            unit->RefreshScreen();

            sound = Unit::SFX_TYPE_IDLE;

            if (unit->GetOrder() == ORDER_BUILD && (unit->GetOrderState() == ORDER_STATE_BUILD_IN_PROGRESS ||
                                                    unit->GetOrderState() == ORDER_STATE_EXECUTING_ORDER)) {
                sound = Unit::SFX_TYPE_BUILDING;

            } else if (unit->GetOrder() == ORDER_CLEAR && unit->GetOrderState() == ORDER_STATE_IN_PROGRESS) {
                sound = Unit::SFX_TYPE_BUILDING;

            } else if (unit->IsPowered()) {
                sound = Unit::SFX_TYPE_BUILDING;
            }

            ResourceManager_GetSoundManager().PlaySfx(unit, sound);

            if (unit->GetUnitList()) {
                unit->MoveToFrontInUnitList();
            }

            GameManager_SelectedUnit = unit;

        } else {
            GameManager_MenuDeleteFlic();
            GameManager_FillOrRestoreWindow(WINDOW_CORNER_FLIC, COLOR_BLACK, true);
            GameManager_FillOrRestoreWindow(WINDOW_STAT_WINDOW, COLOR_BLACK, true);
            GameManager_DeinitPopupButtons(false);
            GameManager_SelectedUnit = nullptr;
        }
    }
}

void GameManager_FillOrRestoreWindow(uint8_t id, int32_t color, bool redraw) {
    WindowInfo* window;
    Image* image;

    window = WindowManager_GetWindow(id);

    switch (id) {
        case WINDOW_CORNER_FLIC: {
            image = GameManager_MenuDisplayControls[MENU_DISPLAY_CONTROL_CORNER_FLIC].image;
        } break;

        case WINDOW_STAT_WINDOW: {
            image = GameManager_MenuDisplayControls[MENU_DISPLAY_CONTROL_STAT_WINDOW].image;
        } break;

        default: {
            image = nullptr;
        } break;
    }

    if (image) {
        image->Write(window);

    } else {
        buf_fill(window->buffer, window->window.lrx - window->window.ulx, window->window.lry - window->window.uly,
                 window->width, color);
    }

    if (redraw) {
        win_draw_rect(window->id, &window->window);
    }
}

void GameManager_DrawInfoDisplayRowIcons(uint8_t* buffer, int32_t full_width, int32_t width, int32_t height,
                                         ResourceID icon, int32_t current_value, int32_t base_value) {
    struct ImageSimpleHeader* image;
    int32_t width_offset;
    int32_t height_offset;
    int32_t buffer_offset;
    int32_t base_value_scaled;
    int32_t base_value_diff;
    int32_t factor;
    int32_t offset;
    int32_t ulx;
    int32_t uly;
    int32_t icon_index;

    if (current_value) {
        image = reinterpret_cast<struct ImageSimpleHeader*>(ResourceManager_LoadResource(icon));

    } else {
        image = reinterpret_cast<struct ImageSimpleHeader*>(
            ResourceManager_LoadResource(static_cast<ResourceID>(icon + 1)));
    }

    if (image) {
        if (base_value > 5) {
            height_offset = ((height - 1) - image->height) / 4;

        } else {
            height_offset = 0;
        }

        buffer_offset = ((((height - 1) - (height_offset * 4)) - image->height) / 2) * full_width;

        base_value_scaled = (base_value + 4) / 5;

        base_value_diff = base_value - ((base_value_scaled - 1) * 5);

        width -= image->width * base_value_scaled;

        width_offset = (base_value_scaled * 4) - (5 - base_value_diff);

        if (width_offset) {
            if (width >= width_offset) {
                factor = width / width_offset;

                if (factor > image->width) {
                    factor = image->width;
                }

                offset = 0;

            } else {
                factor = 1;
                offset = (base_value_scaled + (width_offset - width) - 2) / (base_value_scaled - 1);
            }

        } else {
            factor = image->width;
            offset = 0;
        }

        ulx = (image->width + factor * 4) - offset;

        for (int32_t i = 0; i < base_value; ++i) {
            int32_t buffer_position;

            icon_index = i % 5;
            buffer_position = ulx * (i / 5) + (factor * icon_index);
            uly = icon_index * height_offset;

            UnitStats_DrawImage(&buffer[buffer_offset + buffer_position + uly * full_width], full_width, image);
            --current_value;

            if (current_value == 0) {
                image = reinterpret_cast<struct ImageSimpleHeader*>(
                    ResourceManager_LoadResource(static_cast<ResourceID>(icon + 1)));
            }
        }
    }
}

void GameManager_DrawInfoDisplayRow(const char* label, int32_t window_id, ResourceID icon, int32_t current_value,
                                    int32_t base_value, int32_t factor) {
    WindowInfo* window;
    int32_t width;
    int32_t height;
    int32_t color;
    int32_t size;

    window = WindowManager_GetWindow(window_id);

    width = window->window.lrx - window->window.ulx;
    height = window->window.lry - window->window.uly;

    if (window_id != WINDOW_STAT_ROW_4) {
        draw_line(window->buffer, window->width, 0, height, width, height, 0x3C);
    }

    if (base_value && factor) {
        current_value = std::min(current_value, base_value);

        if (current_value <= base_value / 4) {
            color = COLOR_RED;

            if (icon == SI_HITSB) {
                icon = SI_HITSR;
            }

        } else if (current_value <= base_value / 2) {
            color = COLOR_YELLOW;

            if (icon == SI_HITSB) {
                icon = SI_HITSY;
            }

        } else {
            color = COLOR_GREEN;
        }

        Text_SetFont(GNW_TEXT_FONT_2);

        if (icon == SI_FUEL || icon == SI_GOLD) {
            size = 20;
        } else {
            size = 25;
        }

        if (((factor + base_value - 1) / factor) > size) {
            factor = (size + base_value - 1) / size;
        }

        Text_TextBox(window->buffer, window->width, std::format("{}/{}", current_value, base_value).c_str(), 0, 0, 45,
                     height, color, true, true);

        current_value = (factor + current_value - 1) / factor;
        base_value = (factor + base_value - 1) / factor;

        Text_TextBox(window->buffer, window->width, label, 45, 0, 30, height, 0xA2, false, true);

        width -= 75;

        GameManager_DrawInfoDisplayRowIcons(&window->buffer[75], window->width, width, height, icon, current_value,
                                            base_value);
    }
}

void GameManager_DrawInfoDisplayType2(UnitInfo* unit) {
    int32_t power_need;

    power_need = Cargo_GetPowerConsumptionRate(unit->GetUnitType());

    if (power_need && GameManager_PlayerTeam == unit->team && !Cargo_GetLifeConsumptionRate(unit->GetUnitType())) {
        int32_t current_power_need;
        int32_t current_value;
        int32_t base_value;
        Cargo cargo;

        current_value = 0;
        base_value = 0;

        cargo = Cargo_GetNetProduction(unit);

        current_power_need = cargo.power;

        if (power_need >= 0) {
            GameManager_DrawInfoDisplayRow(_(8d59), WINDOW_STAT_ROW_2, SI_POWER, -current_power_need, power_need, 1);

        } else {
            GameManager_DrawInfoDisplayRow(_(848e), WINDOW_STAT_ROW_2, SI_POWER, current_power_need, -power_need, 1);
        }

        power_need = 0;
        current_power_need = 0;

        for (auto it = UnitsManager_StationaryUnits.Begin(), it_end = UnitsManager_StationaryUnits.End(); it != it_end;
             ++it) {
            if ((*it).GetComplex() == unit->GetComplex()) {
                cargo.power = Cargo_GetPowerConsumptionRate((*it).GetUnitType());

                if (cargo.power >= 0) {
                    base_value += cargo.power;

                } else {
                    power_need -= cargo.power;
                }

                cargo =
                    Cargo_GetNetProductionByOrder(it->Get(), (*it).GetDisplayedProductionOrder(), (*it).IsPowered());

                if (cargo.power >= 0) {
                    current_power_need += cargo.power;

                } else {
                    current_value -= cargo.power;
                }
            }
        }

        if (Cargo_GetPowerConsumptionRate(unit->GetUnitType()) > 0) {
            GameManager_DrawInfoDisplayRow(_(c9b3), WINDOW_STAT_ROW_3, SI_POWER, current_value, base_value, 1);

        } else {
            GameManager_DrawInfoDisplayRow(_(d4ca), WINDOW_STAT_ROW_3, SI_POWER, current_power_need, power_need, 1);
            GameManager_DrawInfoDisplayRow(_(81c5), WINDOW_STAT_ROW_4, SI_POWER, current_value, base_value, 1);
        }
    }
}

void GameManager_DrawInfoDisplayType1(UnitInfo* unit) {
    int32_t life_need;

    life_need = Cargo_GetLifeConsumptionRate(unit->GetUnitType());

    if (life_need && GameManager_PlayerTeam == unit->team) {
        int32_t current_life_need;
        int32_t current_value;
        int32_t base_value;
        Cargo cargo;

        current_value = 0;
        base_value = 0;

        cargo = Cargo_GetNetProduction(unit);

        current_life_need = cargo.life;

        if (life_need >= 0) {
            GameManager_DrawInfoDisplayRow(_(3aea), WINDOW_STAT_ROW_2, SI_WORK, -current_life_need, life_need, 1);

        } else {
            GameManager_DrawInfoDisplayRow(_(1e1a), WINDOW_STAT_ROW_2, SI_WORK, current_life_need, -life_need, 1);
        }

        life_need = 0;
        current_life_need = 0;

        for (auto it = UnitsManager_StationaryUnits.Begin(), it_end = UnitsManager_StationaryUnits.End(); it != it_end;
             ++it) {
            if ((*it).GetComplex() == unit->GetComplex()) {
                cargo.life = Cargo_GetLifeConsumptionRate((*it).GetUnitType());

                if (cargo.life >= 0) {
                    base_value += cargo.life;

                } else {
                    life_need -= cargo.life;
                }

                cargo =
                    Cargo_GetNetProductionByOrder(it->Get(), (*it).GetDisplayedProductionOrder(), (*it).IsPowered());

                if (cargo.life >= 0) {
                    current_life_need += cargo.life;

                } else {
                    current_value -= cargo.life;
                }
            }
        }

        if (Cargo_GetLifeConsumptionRate(unit->GetUnitType()) > 0) {
            GameManager_DrawInfoDisplayRow(_(c6fe), WINDOW_STAT_ROW_3, SI_WORK, current_value, base_value, 1);

        } else {
            GameManager_DrawInfoDisplayRow(_(7be8), WINDOW_STAT_ROW_3, SI_WORK, current_life_need, life_need, 1);
            GameManager_DrawInfoDisplayRow(_(160c), WINDOW_STAT_ROW_4, SI_WORK, current_value, base_value, 1);
        }
    }
}

void GameManager_DrawInfoDisplayType3(UnitInfo* unit) {
    uint32_t current_value;
    uint32_t value_limit;

    if (ini_setting_victory_type == VICTORY_TYPE_SCORE) {
        current_value = ini_setting_victory_limit;

    } else {
        current_value = 0;

        for (int32_t team = PLAYER_TEAM_RED; team < PLAYER_TEAM_MAX - 1; ++team) {
            if (UnitsManager_TeamInfo[team].team_type != TEAM_TYPE_NONE &&
                UnitsManager_TeamInfo[team].team_type != TEAM_TYPE_ELIMINATED) {
                current_value = std::max(UnitsManager_TeamInfo[unit->team].team_points, current_value);
            }
        }
    }

    if (current_value < 1) {
        current_value = 10;
    }

    value_limit = (current_value + 14) / 15;

    GameManager_DrawInfoDisplayRow(_(c54a), WINDOW_STAT_ROW_2, SI_WORK, unit->storage, unit->storage, value_limit);
    GameManager_DrawInfoDisplayRow(_(5f25), WINDOW_STAT_ROW_3, SI_WORK, UnitsManager_TeamInfo[unit->team].team_points,
                                   current_value, value_limit);
}

std::string GameManager_GetUnitStatusMessage(UnitInfo* unit) {
    std::string message;
    const char* const GameManager_OrderStatusMessages[] = {
        _(1f51), _(e96b), _(8dac), _(1d99), _(87c5), _(0010), _(2200), _(feff), _(2c8d), _(ce0f), _(dfe7),
        _(0664), _(5ece), _(68b7), _(6553), _(dc38), _(ab01), _(e2c5), _(1469), _(a4b3), _(5e16), _(6172),
        _(7bcd), _(5f83), _(8115), _(e843), _(7508), _(d80d), _(85f8), _(1925), _(bc06), _(c331)};

    if (unit->IsDisabled() && unit->team != PLAYER_TEAM_ALIEN) {
        message = Text_Format(Message(0x54ba).AddInteger("turns", unit->disabled_turns_remaining));

    } else if (unit->IsOnSentry()) {
        message = GameManager_OrderStatusMessages[ORDER_SENTRY];

    } else {
        const UnitOrderType order = unit->GetDisplayedOrder();

        message = GameManager_OrderStatusMessages[order];

        if ((order == ORDER_AWAIT || order == ORDER_MOVE) && unit->team == GameManager_PlayerTeam) {
            if (unit->auto_survey) {
                message = _(2a38);
            }

            if (unit->disabled_reaction_fire) {
                message = _(c35e);
            }

            if (unit->GetLayingState() == 2) {
                message = _(bd3a);
            }

            if (unit->GetLayingState() == 1) {
                message = _(361e);
            }
        }
    }

    return message;
}

uint8_t GameManager_GetDialogWindowCenterMode() {
    uint8_t result;

    if (GameManager_GameState <= GAME_STATE_3_MAIN_MENU) {
        result = WINDOW_MAIN_WINDOW;

    } else if (ResourceManager_GetSettings()->GetNumericValue("dialog_center_mode")) {
        result = WINDOW_MAIN_WINDOW;

    } else {
        result = WINDOW_MAIN_MAP;
    }

    return result;
}

void GameManager_UpdateInfoDisplay(UnitInfo* unit) {
    if (unit->IsVisibleToTeam(GameManager_PlayerTeam) || GameManager_MaxSpy) {
        SmartPointer<UnitValues> unit_values(unit->GetBaseValues());
        WindowInfo* window;
        uint8_t scaling_factor{0};

        window = WindowManager_GetWindow(WINDOW_CORNER_FLIC);

        Text_SetFont(GNW_TEXT_FONT_2);

        win_print(window->id, GameManager_GetUnitStatusMessage(unit).c_str(), 128, window->window.ulx,
                  window->window.uly + Text_GetHeight(), GNW_TEXT_REFRESH_WINDOW | GNW_TEXT_ALLOW_TRUNCATED | 0xA2);

        GameManager_FillOrRestoreWindow(WINDOW_STAT_WINDOW, COLOR_BLACK, false);

        GameManager_DrawInfoDisplayRow(_(c02c), WINDOW_STAT_ROW_1, SI_HITSB, unit->hits,
                                       unit_values->GetAttribute(ATTRIB_HITS), 4);

        if (unit_values->GetAttribute(ATTRIB_ATTACK)) {
            int32_t ammo;

            if (unit->team == GameManager_PlayerTeam) {
                ammo = unit_values->GetAttribute(ATTRIB_AMMO);

            } else {
                ammo = 0;
            }

            GameManager_DrawInfoDisplayRow(_(5027), WINDOW_STAT_ROW_2, SI_AMMO, unit->ammo, ammo, 1);

        } else {
            uint8_t cargo_type;
            int32_t storage_value;

            cargo_type = ResourceManager_GetUnit(unit->GetUnitType()).GetCargoType();
            storage_value = unit_values->GetAttribute(ATTRIB_STORAGE);

            if (storage_value <= 4) {
                scaling_factor = 1;

            } else if (storage_value <= 8) {
                scaling_factor = 2;

            } else {
                scaling_factor = 3;
            }

            if (cargo_type < Unit::CargoType::CARGO_TYPE_LAND) {
                scaling_factor = 10;
            }

            if (unit->team != GameManager_PlayerTeam && !GameManager_MaxSpy) {
                scaling_factor = 0;
            }

            GameManager_DrawInfoDisplayRow(_(1274), WINDOW_STAT_ROW_2, ReportStats_CargoIcons[cargo_type * 2],
                                           unit->storage, storage_value, scaling_factor);
        }

        GameManager_DrawInfoDisplayRow(_(c372), WINDOW_STAT_ROW_3, SI_SPEED, unit->speed,
                                       unit_values->GetAttribute(ATTRIB_SPEED), 1);

        GameManager_DrawInfoDisplayRow(
            _(2bce), WINDOW_STAT_ROW_4, SI_SHOTS, unit->shots,
            std::min(unit_values->GetAttribute(ATTRIB_ROUNDS), unit_values->GetAttribute(ATTRIB_AMMO)), 1);

        if (unit_values->GetAttribute(ATTRIB_STORAGE) == 0) {
            GameManager_DrawInfoDisplayType2(unit);
        }

        if (unit->GetUnitType() == GREENHSE && unit->team == GameManager_PlayerTeam) {
            GameManager_DrawInfoDisplayType3(unit);

        } else {
            GameManager_DrawInfoDisplayType1(unit);
        }

        if ((unit->team == GameManager_PlayerTeam || GameManager_MaxSpy) &&
            unit_values->GetAttribute(ATTRIB_STORAGE) > 0 && (unit->flags & STATIONARY) &&
            ResourceManager_GetUnit(unit->GetUnitType()).GetCargoType() >= Unit::CargoType::CARGO_TYPE_RAW &&
            ResourceManager_GetUnit(unit->GetUnitType()).GetCargoType() <= Unit::CargoType::CARGO_TYPE_GOLD) {
            Cargo materials;
            Cargo capacity;
            int32_t value{0};
            int32_t value_limit{0};

            unit->GetComplex()->GetCargoInfo(materials, capacity);

            switch (ResourceManager_GetUnit(unit->GetUnitType()).GetCargoType()) {
                case Unit::CargoType::CARGO_TYPE_RAW: {
                    value = materials.raw;
                    value_limit = capacity.raw;
                } break;

                case Unit::CargoType::CARGO_TYPE_FUEL: {
                    value = materials.fuel;
                    value_limit = capacity.fuel;
                } break;

                case Unit::CargoType::CARGO_TYPE_GOLD: {
                    value = materials.gold;
                    value_limit = capacity.gold;
                } break;
            }

            GameManager_DrawInfoDisplayRow(
                _(d28b), WINDOW_STAT_ROW_3,
                ReportStats_CargoIcons[ResourceManager_GetUnit(unit->GetUnitType()).GetCargoType() * 2], value,
                value_limit, scaling_factor);
        }

        window = WindowManager_GetWindow(WINDOW_STAT_WINDOW);

        win_draw_rect(window->id, &window->window);
    }
}

void GameManager_MenuInitButtons(bool mode) {
    WindowInfo* window;
    int32_t r_value;
    int32_t p_value;
    uint32_t flags;
    const auto mission = ResourceManager_GetMissionManager()->GetMission();
    const auto mission_description = mission->GetDescription();

    window = WindowManager_GetWindow(WINDOW_CORNER_FLIC);

    GameManager_MenuItems[MENU_GUI_ITEM_FILES_BUTTON].label = _(abc7);
    GameManager_MenuItems[MENU_GUI_ITEM_PREFS_BUTTON].label = _(6696);
    GameManager_MenuItems[MENU_GUI_ITEM_PREV_BUTTON].label = _(7391);
    GameManager_MenuItems[MENU_GUI_ITEM_DONE_BUTTON].label = _(e2e9);
    GameManager_MenuItems[MENU_GUI_ITEM_NEXT_BUTTON].label = _(1ff5);
    GameManager_MenuItems[MENU_GUI_ITEM_REPORTS_BUTTON].label = _(dacc);
    GameManager_MenuItems[MENU_GUI_ITEM_SURVEY_BUTTON].label = _(211b);
    GameManager_MenuItems[MENU_GUI_ITEM_STATUS_BUTTON].label = _(920e);
    GameManager_MenuItems[MENU_GUI_ITEM_COLORS_BUTTON].label = _(88c4);
    GameManager_MenuItems[MENU_GUI_ITEM_HITS_BUTTON].label = _(5995);
    GameManager_MenuItems[MENU_GUI_ITEM_AMMO_BUTTON].label = _(7429);
    GameManager_MenuItems[MENU_GUI_ITEM_RANGE_BUTTON].label = _(5de7);
    GameManager_MenuItems[MENU_GUI_ITEM_SCAN_BUTTON].label = _(ea1c);
    GameManager_MenuItems[MENU_GUI_ITEM_GRID_BUTTON].label = _(0d7d);
    GameManager_MenuItems[MENU_GUI_ITEM_NAMES_BUTTON].label = _(c3b2);
    GameManager_MenuItems[MENU_GUI_ITEM_ENDTURN_BUTTON].label = _(6af6);

    if (mission_description.empty() || Remote_IsNetworkGame) {
        GameManager_MenuItems[MENU_GUI_ITEM_CHAT_BUTTON].gfx = CHAT_OFF;
        GameManager_MenuItems[MENU_GUI_ITEM_CHAT_BUTTON].label = _(ea1a);

    } else {
        GameManager_MenuItems[MENU_GUI_ITEM_CHAT_BUTTON].gfx = GOAL_OFF;
        GameManager_MenuItems[MENU_GUI_ITEM_CHAT_BUTTON].label = _(cdbf);
    }

    for (uint32_t i = 0; i < sizeof(GameManager_MenuItems) / sizeof(struct MenuGuiItem); ++i) {
        delete GameManager_MenuItems[i].button;
        GameManager_MenuItems[i].button = nullptr;

        if (i != MENU_GUI_ITEM_ENDTURN_BUTTON || mode) {
            window = WindowManager_GetWindow(GameManager_MenuItems[i].wid);

            GameManager_MenuItems[i].button = new (std::nothrow)
                Button(GameManager_MenuItems[i].gfx, static_cast<ResourceID>(GameManager_MenuItems[i].gfx + 1),
                       window->window.ulx, window->window.uly);
            r_value = 1000 + GameManager_MenuItems[i].wid;
            p_value = r_value;

            flags = 0x20;
            Text_SetFont(GNW_TEXT_FONT_2);

            if (i == MENU_GUI_ITEM_ENDTURN_BUTTON) {
                flags |= 0x4;
                Text_SetFont(GNW_TEXT_FONT_5);
            }

            if (i <= MENU_GUI_ITEM_CHAT_BUTTON) {
                p_value = GNW_INPUT_PRESS + GameManager_MenuItems[i].wid;
            } else {
                flags |= 0x1;
            }

            GameManager_MenuItems[i].button->SetFlags(flags);
            GameManager_MenuItems[i].button->SetRValue(r_value);
            GameManager_MenuItems[i].button->SetPValue(p_value);

            if (GameManager_MenuItems[i].label) {
                if (i == MENU_GUI_ITEM_ENDTURN_BUTTON) {
                    GameManager_MenuItems[i].button->SetCaption(
                        GameManager_MenuItems[i].label, GameManager_MenuItemLabelOffsets[i].x,
                        GameManager_MenuItemLabelOffsets[i].y, FontColor(0xA0, 0xA2, 0xE6),
                        FontColor(0xA0, 0xA2, 0xE6));
                } else {
                    GameManager_MenuItems[i].button->SetCaption(
                        GameManager_MenuItems[i].label, GameManager_MenuItemLabelOffsets[i].x,
                        GameManager_MenuItemLabelOffsets[i].y, FontColor(0xA2, 0xA7, 0xE6),
                        FontColor(0xA2, 0xA3, 0x24));
                }
            }

            GameManager_MenuItems[i].button->RegisterButton(window->id);

            if (i == MENU_GUI_ITEM_ENDTURN_BUTTON) {
                GameManager_MenuItems[i].button->Disable();
            }

            GameManager_MenuItems[i].button->Enable();
        }
    }
}

void GameManager_MenuDeinitButtons() {
    GameManager_CloseUnitNameField();

    for (uint32_t i = 0; i < sizeof(GameManager_MenuItems) / sizeof(struct MenuGuiItem); ++i) {
        delete GameManager_MenuItems[i].button;
        GameManager_MenuItems[i].button = nullptr;
    }
}

/* Closes the field in which the player types the name of the selected unit. It ends with the selection at the latest.
 */
void GameManager_CloseUnitNameField() {
    delete GameManager_TextEditUnitName;
    GameManager_TextEditUnitName = nullptr;
}

void GameManager_DrawBuilderUnitStatusMessage(UnitInfo* unit) {
    Message message("");

    if (unit->GetUnitType() == BULLDOZR) {
        message = Message(0xb9b7).AddInteger("turns", unit->build_time);

    } else if (unit->IsHoldingFinishedUnit()) {
        const std::string& finished_unit = ResourceManager_GetUnit(unit->GetParent()->GetUnitType()).GetId();

        if (unit->flags & STATIONARY) {
            message = Message(0x1200).AddNoun("unit", finished_unit);

        } else {
            message = Message(0x276c)
                          .AddNoun("unit", finished_unit)
                          .AddNoun("builder", ResourceManager_GetUnit(unit->GetUnitType()).GetId());
        }

    } else {
        SmartObjectArray<ResourceID> build_list = unit->GetBuildList();

        SDL_assert(build_list.GetCount() > 0);

        if (unit->GetOrder() == ORDER_CANCEL_BUILD || unit->IsBuildSuspended()) {
            message = Message(0xcdf8)
                          .AddNoun("unit", ResourceManager_GetUnit(*build_list[0]).GetId())
                          .AddInteger("turns", unit->build_time);

        } else {
            int32_t turns_to_build;

            unit->GetTurnsToBuild(*build_list[0], unit->GetBuildRate(), &turns_to_build);

            message = Message(0xee24)
                          .AddNoun("unit", ResourceManager_GetUnit(*build_list[0]).GetId())
                          .AddInteger("turns", turns_to_build);
        }
    }

    MessageManager_DrawMessage(message, MESSAGE_BOX_INFO, MESSAGE_BOX_MODELESS);
}

void GameManager_DrawDisabledUnitStatusMessage(UnitInfo* unit) {
    MessageManager_DrawMessage(Message(0xbda4).AddInteger("turns", unit->disabled_turns_remaining), MESSAGE_BOX_INFO,
                               MESSAGE_BOX_MODELESS);
}

void GameManager_PlayUnitStatusVoice(UnitInfo* unit) {
    bool is_ammo_low;
    bool is_ammo_depleted;
    bool is_movement_exhausted;
    bool is_damaged;
    bool is_critical;

    int32_t unit_ammo;
    int32_t unit_hits;

    is_ammo_low = false;
    is_ammo_depleted = false;
    is_movement_exhausted = false;
    is_damaged = false;
    is_critical = false;

    ResourceManager_GetSoundManager().PlayVoice(V_START, V_START2, -1);

    unit_ammo = unit->GetBaseValues()->GetAttribute(ATTRIB_AMMO);

    if (unit_ammo) {
        is_ammo_depleted = unit->ammo == 0;
        is_ammo_low = unit->ammo <= (unit_ammo / 4);
    }

    if (unit->flags & (MOBILE_AIR_UNIT | MOBILE_SEA_UNIT | MOBILE_LAND_UNIT)) {
        is_movement_exhausted = unit->speed == 0;
    }

    unit_hits = unit->GetBaseValues()->GetAttribute(ATTRIB_HITS);

    if (unit->flags & (MOBILE_AIR_UNIT | MOBILE_SEA_UNIT | MOBILE_LAND_UNIT | STATIONARY)) {
        is_damaged = unit->hits <= (unit_hits / 2);
        is_critical = unit->hits <= (unit_hits / 4);
    }

    if (is_ammo_depleted) {
        ResourceManager_GetSoundManager().PlayVoice(V_M142, V_F142);

    } else if (is_ammo_low) {
        ResourceManager_GetSoundManager().PlayVoice(V_M138, V_F138);
    }

    if (is_movement_exhausted) {
        ResourceManager_GetSoundManager().PlayVoice(V_M145, V_F145);
    }

    if (is_critical) {
        ResourceManager_GetSoundManager().PlayVoice(V_M154, V_F155);

    } else if (is_damaged) {
        ResourceManager_GetSoundManager().PlayVoice(V_M150, V_F151);
    }

    if (!is_ammo_depleted && !is_ammo_low && !is_movement_exhausted && !is_damaged) {
        if (unit->GetUnitType() == SURVEYOR) {
            ResourceManager_GetSoundManager().PlayVoice(V_M191, V_F192);

        } else if (unit->GetOrder() == ORDER_MOVE_TO_ATTACK) {
            ResourceManager_GetSoundManager().PlayVoice(V_M196, V_F198);

        } else if (unit->IsOnSentry() && (unit->flags & (MOBILE_AIR_UNIT | MOBILE_SEA_UNIT | MOBILE_LAND_UNIT))) {
            ResourceManager_GetSoundManager().PlayVoice(V_M158, V_F158);

        } else if ((unit->GetOrder() == ORDER_AWAIT || unit->GetOrder() == ORDER_MOVE) && unit->GetLayingState() == 2) {
            ResourceManager_GetSoundManager().PlayVoice(V_M181, V_F182);

        } else if ((unit->GetOrder() == ORDER_AWAIT || unit->GetOrder() == ORDER_MOVE) && unit->GetLayingState() == 1) {
            ResourceManager_GetSoundManager().PlayVoice(V_M186, V_F187);

        } else if (unit->GetOrder() == ORDER_CLEAR) {
            ResourceManager_GetSoundManager().PlayVoice(V_M171, V_F171);

        } else if (unit->GetOrder() == ORDER_BUILD) {
            if (unit->GetOrderState() == ORDER_STATE_BUILDING_READY) {
                ResourceManager_GetSoundManager().PlayVoice(V_M162, V_F165);

            } else if (unit->GetOrderState() == ORDER_STATE_UNIT_READY) {
                ResourceManager_GetSoundManager().PlayVoice(V_M166, V_F169);

            } else {
                ResourceManager_GetSoundManager().PlayVoice(V_M284, V_F284);
            }

        } else if (unit->GetUnitType() == RESEARCH && unit->IsSwitchedOn() &&
                   UnitsManager_TeamInfo[unit->team].research_topics[unit->research_topic].turns_to_complete == 0) {
            ResourceManager_GetSoundManager().PlayVoice(V_M093, V_F093);

        } else if (unit->flags & (MOBILE_AIR_UNIT | MOBILE_SEA_UNIT | MOBILE_LAND_UNIT)) {
            ResourceManager_GetSoundManager().PlayVoice(V_M001, V_F004);
        }
    }
}

void GameManager_DrawUnitStatusMessage(UnitInfo* unit) {
    const auto mission_category = ResourceManager_GetMissionManager()->GetMission()->GetCategory();

    if (unit->IsDisabled() && unit->team != PLAYER_TEAM_ALIEN) {
        GameManager_DrawDisabledUnitStatusMessage(unit);
    }

    if (mission_category == MISSION_CATEGORY_TRAINING) {
        MessageManager_DrawMessage(
            Message(ResourceManager_GetUnit(unit->GetUnitType()).GetTutorialDescription().data()), MESSAGE_BOX_INFO,
            MESSAGE_BOX_MODELESS);
    }

    if (unit->GetOrder() == ORDER_BUILD || unit->GetOrder() == ORDER_CLEAR || unit->GetOrder() == ORDER_CANCEL_BUILD ||
        unit->IsBuildSuspended()) {
        GameManager_DrawBuilderUnitStatusMessage(unit);
    }
}

void GameManager_MenuDeinitDisplayControls() {
    if (GameManager_DisplayControlsInitialized) {
        delete Gamemanager_FlicButton;
        Gamemanager_FlicButton = nullptr;

        GameManager_MenuDeinitButtons();

        for (uint32_t i = 0; i < sizeof(GameManager_MenuDisplayControls) / sizeof(struct MenuDisplayControl); ++i) {
            delete GameManager_MenuDisplayControls[i].image;
            GameManager_MenuDisplayControls[i].image = nullptr;

            delete GameManager_MenuDisplayControls[i].button;
            GameManager_MenuDisplayControls[i].button = nullptr;
        }

        GameManager_DisplayControlsInitialized = false;
        GameManager_IsMainMenuEnabled = false;
    }
}

void GameManager_SpawnNewUnits(uint16_t team, SmartList<UnitInfo>* units, uint32_t* counts) {
    for (auto it = units->Begin(), it_end = units->End(); it != it_end; ++it) {
        if ((*it).team == team && (*it).build_time && (*it).IsBuildRunning()) {
            if ((*it).build_time <= (*it).GetBuildRate()) {
                (*it).build_time = 0;

                if ((*it).GetUnitType() != BULLDOZR) {
                    ++counts[(*it).GetConstructedUnitType()];
                }

                (*it).SpawnNewUnit();

            } else {
                (*it).build_time -= (*it).GetBuildRate();
            }
        }
    }
}

/* Shows the player what the turn has brought: the new units of each type.
 */
void GameManager_ReportNewUnitsMessage(uint32_t* counts) {
    std::vector<Message> units;
    uint32_t unit_count = 0;
    bool flag = false;

    for (int32_t unit_type = 0; unit_type < UNIT_END; ++unit_type) {
        if (counts[unit_type]) {
            if (BuildMenu_GetTurnsToBuild(static_cast<ResourceID>(unit_type), GameManager_PlayerTeam) > 1) {
                flag = true;
            }

            unit_count += counts[unit_type];

            units.push_back(Message(0xc64e)
                                .AddNoun("unit", ResourceManager_GetUnit(static_cast<ResourceID>(unit_type)).GetId())
                                .AddInteger("count", counts[unit_type]));
        }
    }

    if (flag) {
        if (unit_count == 1) {
            ResourceManager_GetSoundManager().PlayVoice(V_M215, V_F217);

        } else {
            ResourceManager_GetSoundManager().PlayVoice(V_M206, V_F207);
        }
    }

    MessageManager_DrawMessage(Message(0x9733)
                                   .AddIndex("turn", GameManager_TurnCounter)
                                   .AddList("units", units)
                                   .AddInteger("total", unit_count),
                               MESSAGE_BOX_INFO, MESSAGE_BOX_MODELESS, false, true);
}

void GameManager_ProgressBuildState(uint16_t team) {
    uint32_t unit_counters[UNIT_END];

    ResearchMenu_NewTurn(team);

    memset(unit_counters, 0, sizeof(unit_counters));

    GameManager_SpawnNewUnits(team, &UnitsManager_GroundCoverUnits, unit_counters);
    GameManager_SpawnNewUnits(team, &UnitsManager_MobileLandSeaUnits, unit_counters);
    GameManager_SpawnNewUnits(team, &UnitsManager_StationaryUnits, unit_counters);
    GameManager_SpawnNewUnits(team, &UnitsManager_MobileAirUnits, unit_counters);

    if (UnitsManager_TeamInfo[team].team_type == TEAM_TYPE_PLAYER || GameManager_PlayerTeam == team) {
        GameManager_ReportNewUnitsMessage(unit_counters);

        if (GameManager_TurnCounter == 1 && GameManager_LandedComputerCount < GameManager_ComputerCount) {
            MessageManager_DrawMessage(Message(0xdf14)
                                           .AddInteger("landed", GameManager_LandedComputerCount)
                                           .AddInteger("total", GameManager_ComputerCount),
                                       MESSAGE_BOX_INFO, MESSAGE_BOX_MODELESS, false, true);
        }
    }

    const auto& complexes = UnitsManager_TeamInfo[team].team_units->GetComplexes();

    for (auto it = complexes.Begin(), it_end = complexes.End(); it != it_end; ++it) {
        Access_UpdateResourcesTotal(it->Get());
        GameManager_OptimizeProduction(team, it->Get(), false, true);
    }

    GameManager_GameState = GAME_STATE_8_IN_GAME;
}

void GameManager_DrawProximityZones(int32_t grid_x, int32_t grid_y) {
    const int32_t center_x = grid_x * GFX_MAP_TILE_SIZE + GFX_MAP_TILE_SIZE / 2;
    const int32_t center_y = grid_y * GFX_MAP_TILE_SIZE + GFX_MAP_TILE_SIZE / 2;
    int32_t ini_proximity_range;
    int32_t ini_exclude_range;
    Rect bounds;

    GameManager_UpdateDrawBounds();

    GameManager_SiteCell = Point(grid_x, grid_y);
    GameManager_SiteExclusionRadius = 0;
    GameManager_SiteProximityRadius = 0;

    ini_proximity_range = ResourceManager_GetSettings()->GetNumericValue("proximity_range");
    ini_exclude_range = ResourceManager_GetSettings()->GetNumericValue("exclude_range");

    for (int32_t proximity_range = 1; proximity_range <= ini_proximity_range; ++proximity_range) {
        GameManager_SiteProximityRadius = proximity_range;

        if (GameManager_SiteExclusionRadius < ini_exclude_range) {
            ++GameManager_SiteExclusionRadius;
        }

        bounds.ulx = center_x - (proximity_range << 6);
        bounds.lrx = center_x + (proximity_range << 6);
        bounds.uly = center_y - (proximity_range << 6);
        bounds.lry = center_y + (proximity_range << 6);

        GameManager_AddDrawBounds(&bounds);

        while (!GameManager_ProcessTick(false)) {
            MouseEvent::ProcessInput();
        }
    }
}

Point GameManager_GetMinimapPosition() {
    const double scale = WindowManager_GetScale();
    double map_scale;
    WindowInfo* minimap = WindowManager_GetWindow(WINDOW_MINIMAP);
    Point minimap_position;
    constexpr int32_t minimap_slot_size{112};
    Rect minimap_bounds;
    Point mouse_position{GameManager_MouseX, GameManager_MouseY};
    Point window_offset{ResourceManager_MinimapWindowOffset};

    if (GameManager_DisplayButtonMinimap2x) {
        window_offset.x /= 2;
        window_offset.y /= 2;
    }

    minimap_bounds.ulx = minimap->window.ulx + ResourceManager_MinimapWindowOffset.x;
    minimap_bounds.uly = minimap->window.uly + ResourceManager_MinimapWindowOffset.y;
    minimap_bounds.lrx = minimap_bounds.ulx + ResourceManager_MinimapWindowSize.x + 1;
    minimap_bounds.lry = minimap_bounds.uly + ResourceManager_MinimapWindowSize.y + 1;

    if (Access_IsInsideBounds(&minimap_bounds, &mouse_position)) {
        minimap_position.x = (GameManager_MouseX - minimap->window.ulx - ResourceManager_MinimapWindowOffset.x) / scale;
        minimap_position.y = (GameManager_MouseY - minimap->window.uly - ResourceManager_MinimapWindowOffset.y) / scale;

        if (ResourceManager_MapSize.x >= ResourceManager_MapSize.y) {
            map_scale = ResourceManager_MapSize.x / static_cast<double>(minimap_slot_size);

        } else {
            map_scale = ResourceManager_MapSize.y / static_cast<double>(minimap_slot_size);
        }

        minimap_position.x *= map_scale;
        minimap_position.y *= map_scale;

        minimap_position.x = std::min(ResourceManager_MapSize.x - 1, std::max<int32_t>(0, minimap_position.x));
        minimap_position.y = std::min(ResourceManager_MapSize.y - 1, std::max<int32_t>(0, minimap_position.y));

        if (GameManager_DisplayButtonMinimap2x) {
            minimap_position.x = (minimap_position.x / 2) + GameManager_GridCenterOffset.x;
            minimap_position.y = (minimap_position.y / 2) + GameManager_GridCenterOffset.y;
        }

    } else {
        minimap_position.x = -1;
        minimap_position.y = -1;
    }

    return minimap_position;
}

bool GameManager_IsActiveTurn(uint16_t team) {
    return (GameManager_PlayMode != PLAY_MODE_TURN_BASED || GameManager_ActiveTurnTeam == team);
}

/* Whether the player at this computer gives orders now: the team whose turn it is plays here and its turn goes on; in
 * simultaneous moves until every team has ended the turn.
 */
bool GameManager_IsPlayerTurn() {
    return !(GameManager_GameState == GAME_STATE_9_END_TURN && GameManager_PlayMode != PLAY_MODE_SIMULTANEOUS_MOVES) &&
           UnitsManager_TeamInfo[GameManager_ActiveTurnTeam].team_type == TEAM_TYPE_PLAYER;
}

/* Whether the player gives the unit an order now: in the player's turn, to a unit that takes the player's orders.
 */
bool GameManager_IsPlayerOrderAdmitted(UnitInfo* unit) {
    return GameManager_IsPlayerTurn() && OrderGate_Admit(unit, ORDER_ISSUER_PLAYER, GameManager_PlayerTeam);
}

/* Whether the unit's popup opens, by the mouse or by its keys: for a unit that the player gives an order now, but not
 * for a group on the move, nor for a builder that chooses a site or waits on the site of the building it finished. A
 * click on such a unit does not reach its popup either.
 */
bool GameManager_IsPopupAdmitted(UnitInfo* unit) {
    return GameManager_IsPlayerOrderAdmitted(unit) && !Access_IsGroupOrderInterrupted(unit) &&
           (!(unit->flags & MOBILE_LAND_UNIT) ||
            (unit->GetOrderState() != ORDER_STATE_UNIT_READY && unit->GetOrderState() != ORDER_STATE_SELECT_SITE));
}

/* Whether the team ends its turn now: it is the team's turn, and the team has not ended it yet.
 */
bool GameManager_CanEndTurn(uint16_t team) {
    return !UnitsManager_TeamInfo[team].finished_turn && GameManager_IsActiveTurn(team);
}
