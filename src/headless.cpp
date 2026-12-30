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

/* headless.txt gets these lines, teams are 0 red, 1 green, 2 blue and 3 gray:
 *   START seed <n> load <save slot or 0> world <n> <map> pid <n>
 *   TURN <n> s <seconds since the start> tick <n> MB <memory> | <team>: t<type> s<victory state> m<armed>/<all mobile>
 *       b<armed>/<all buildings> p<points> ... | in play <teams> of <teams>
 *   OUT turn <n> tick <n>, the turn ran out of time before all teams had ended it
 *   ECO <turn> <team> raw <stock>/<capacity> y<yield>/<highest yield> u<use>/<use of all plants at 1x> fuel ... gold
 * ... mines <n> | <plants> <n> b<building> r<holding a finished unit> i<idle> w<orders that wait> p<projects>/<of them
 *       with a builder> ... | <builders> <n> b<building> i<without a task> ...
 *   USE <turn> <team> <task at the root>=<armed mobile units> ...
 *   ASSERT turn <n> tick <n>: <function> (<file>:<line>) #<times>: <condition>, with the call stack of the first ones
 *   LOG, LONG and BUSY, the AI log is on until the turn ends: after an assertion, for a turn of many ticks, and for a
 *       game that hardly gets on, as in an endless loop between tasks. After 500 MB in one turn the AI log goes off
 *       again, with one more LOG line.
 *   HANG turn <n> tick <n> seconds <n>, the turn does not end
 *   ERROR <what a box would tell the player>
 *   END <reason> turn <n> tick <n> seconds <n> assertions <n>, a file without it is of a game that runs or crashed. The
 *       reasons are WON, GAME LIMIT, LIMIT (--turns), NOBODY LEFT, BROKEN OFF and NOT STARTED.
 */

#include "headless.hpp"

#if !defined(NDEBUG)

#include <SDL3/SDL.h>
#include <unistd.h>

#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#include <io.h>
#include <windows.h>
// psapi.h needs windows.h before it
#include <psapi.h>
#else
#include <sys/resource.h>
#endif /* defined(_WIN32) */

#include <algorithm>
#include <atomic>
#include <charconv>
#include <chrono>
#include <condition_variable>
#include <cstdio>
#include <ctime>
#include <filesystem>
#include <format>
#include <fstream>
#include <limits>
#include <map>
#include <mutex>
#include <nlohmann/json-schema.hpp>
#include <nlohmann/json.hpp>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>

#include "ailog.hpp"
#include "aiplayer.hpp"
#include "cargo.hpp"
#include "crash_reporter.hpp"
#include "game_manager.hpp"
#include "menu.hpp"
#include "missionmanager.hpp"
#include "order_log.hpp"
#include "randomizer.hpp"
#include "resource_manager.hpp"
#include "saveload.hpp"
#include "settings.hpp"
#include "task_manager.hpp"
#include "taskcreate.hpp"
#include "textcase.hpp"
#include "unit.hpp"
#include "units_manager.hpp"
#include "window_manager.hpp"
#include "winloss.hpp"

/* An option of the command line with the placeholder of its value. One that stands for a setting also has the names of
 * the setting's values, from 0 on.
 */
struct Headless_Option {
    std::string_view name;
    std::string_view value;
    std::string_view help;
    std::string_view setting;
    std::vector<std::string_view> value_names;
};

using Headless_Arguments = std::vector<std::pair<const Headless_Option*, std::string>>;

/* The plants of one type: all, those that build, hold a finished unit or are idle, the orders that wait for one, and
 * the projects for new ones, all and those with a builder.
 */
struct Headless_Plants {
    ResourceID type;
    std::string_view name;
    int32_t count;
    int32_t building;
    int32_t ready;
    int32_t idle;
    int32_t waiting;
    int32_t projects;
    int32_t staffed;
};

struct Headless_Builders {
    ResourceID type;
    std::string_view name;
    int32_t count;
    int32_t building;
    int32_t idle;
};

static const std::vector<Headless_Option> Headless_Options = {
    {"--headless", "<folder>", "play in this folder, it gets the settings, logs and saves of the game", "", {}},
    {"--map", "<map>", "the map", "world", {"SNOW_1",   "SNOW_2",   "SNOW_3",   "SNOW_4",   "SNOW_5",   "SNOW_6",
                                            "CRATER_1", "CRATER_2", "CRATER_3", "CRATER_4", "CRATER_5", "CRATER_6",
                                            "GREEN_1",  "GREEN_2",  "GREEN_3",  "GREEN_4",  "GREEN_5",  "GREEN_6",
                                            "DESERT_1", "DESERT_2", "DESERT_3", "DESERT_4", "DESERT_5", "DESERT_6"}},
    {"--computers", "<1 to 4>", "the number of teams", "", {}},
    {"--difficulty",
     "<level>",
     "how well the computers play",
     "opponent",
     {"clueless", "apprentice", "average", "expert", "master", "god"}},
    {"--play-mode", "<mode>", "one team after the other or all at once", "play_mode", {"turn-based", "simultaneous"}},
    {"--credits", "<number>", "the starting credits of a team", "start_gold", {}},
    {"--raw", "<level>", "the raw materials on the map", "raw_resource", {"poor", "medium", "rich"}},
    {"--fuel", "<level>", "the fuel on the map", "fuel_resource", {"poor", "medium", "rich"}},
    {"--gold", "<level>", "the gold on the map", "gold_resource", {"poor", "medium", "rich"}},
    {"--derelicts", "<level>", "the alien derelicts on the map", "alien_derelicts", {"none", "rare", "common"}},
    {"--victory", "<type>", "what the victory limit counts", "victory_type", {"turns", "score"}},
    {"--victory-limit", "<number>", "the turn or the score that ends the game", "victory_limit", {}},
    {"--set", "<setting>=<value>", "any other setting of settings.json", "", {}},
    {"--load", "<slot>", "go on with a save of the folder or, if it is not there, of the player", "", {}},
    {"--turns", "<number>", "end after this many turns", "", {}},
    {"--turn-time", "<seconds>", "the longest turn, counted in the game at 24 ticks per second, else 3600", "", {}},
    {"--seed", "<number>", "the seed of the random numbers, else the clock", "", {}},
    {"--ai-log", "", "write the AI log of all turns", "", {}},
    {"--hang-minutes", "<minutes>", "report a turn that lasts longer, else 20", "", {}},
    {"--help", "", "show this list", "", {}},
};

/* The settings of every hidden game: no waiting between two ticks, a small picture once per second, no sounds and
 * films, which would also use random numbers, a save every turn, the order log and no AI log.
 */
static constexpr std::pair<const char*, int32_t> Headless_ModeSettings[] = {
    {"timer_mode", 0},     {"max_frame_rate", 1},  {"enhanced_graphics", 0}, {"screen_mode", 0},
    {"window_width", 640}, {"window_height", 480}, {"disable_music", 1},     {"disable_fx", 1},
    {"disable_voice", 1},  {"disable_movie", 1},   {"auto_save", 1},         {"log_file_debug", 0},
    {"order_log", 1},
};

// exit code of a game that was played to its end with assertions on the way
static constexpr int Headless_ExitCodeAssertions = 2;

static constexpr uint32_t Headless_LinesPerAssertion = 200;
static constexpr uint32_t Headless_StacksPerAssertion = 5;
static constexpr uint32_t Headless_AssertionLimit = 100000;

// a longer turn turns the AI log on
static constexpr uint32_t Headless_LongTurnTicks = 5000;

// so does a game that plays no more than this many ticks per second for this many seconds in a row
static constexpr uint32_t Headless_BusyTicks = 30;
static constexpr int32_t Headless_BusySeconds = 8;
static constexpr int32_t Headless_BusyLogs = 3;

// the AI log of one turn ends at this size, a turn that never ends would fill the disk with it
static constexpr uint64_t Headless_LogLimit = 500'000'000;

static bool Headless_Active;
static bool Headless_HasOwnSettings;
static std::filesystem::path Headless_Folder;
static std::vector<std::pair<std::string, std::string>> Headless_Settings;
static uint32_t Headless_Seed;
static int32_t Headless_LoadSlot;
static int32_t Headless_TurnLimit;
static int32_t Headless_TurnTime;
static int32_t Headless_HangMinutes = 20;

static std::ofstream Headless_File;
static std::mutex Headless_FileMutex;
static std::chrono::steady_clock::time_point Headless_StartTime;
static bool Headless_IsStarted;
static const char* Headless_EndReason;
static int32_t Headless_FirstTurn = -1;
static std::atomic<uint32_t> Headless_AssertionCount;

static std::thread Headless_Watch;
static std::mutex Headless_WatchMutex;
static std::condition_variable Headless_WatchEvent;
static bool Headless_IsWatchEnding;
static std::atomic<int32_t> Headless_LastTurn;
static std::atomic<uint32_t> Headless_LastTurnTick;
static std::atomic<int64_t> Headless_LastTurnSeconds;
static std::atomic<bool> Headless_IsTurnLogged;
static std::atomic<bool> Headless_IsLogFull;
static std::atomic<uint64_t> Headless_LogStart;

bool Headless_IsActive() noexcept { return Headless_Active; }

static int64_t Headless_GetSeconds() {
    return std::chrono::duration_cast<std::chrono::seconds>(std::chrono::steady_clock::now() - Headless_StartTime)
        .count();
}

/* Writes to headless.txt, safe on any thread.
 */
static void Headless_Write(const std::string_view text) {
    const std::lock_guard<std::mutex> lock(Headless_FileMutex);

    Headless_File << text << std::flush;
}

/* Prints to the console that the program was started from, as it has none of its own.
 */
static void Headless_Print(std::FILE* const stream, const std::string& text) {
#if defined(_WIN32)
    if (_fileno(stream) < 0 && AttachConsole(ATTACH_PARENT_PROCESS)) {
        (void)std::freopen("CONOUT$", "w", stdout);
        (void)std::freopen("CONOUT$", "w", stderr);
    }
#endif /* defined(_WIN32) */

    (void)std::fputs(text.c_str(), stream);
    (void)std::fflush(stream);
}

void Headless_ReportMessage(const std::string_view message) {
    if (Headless_Active) {
        std::string text(message.substr(0, message.find_last_not_of(" \r\n") + 1));

        std::replace(text.begin(), text.end(), '\n', ' ');

        Headless_Write(std::format("ERROR {}\n", text));

        if (!Headless_IsStarted) {
            Headless_Print(stderr, text + "\n");
        }
    }
}

/* Tells why the game does not start and ends the program.
 */
[[noreturn]] static void Headless_RefuseStart(const std::string& message) {
    Headless_ReportMessage(message);

    std::exit(EXIT_FAILURE);
}

static void Headless_ShowHelp() {
    std::string text(
        "max-port --headless <folder> [<option> ...]\n\n"
        "Plays a game of computers without a window, a sound or a box, and writes its course into headless.txt in the "
        "folder. A folder without a settings.json gets a copy of the player's own with computers in all seats that are "
        "not empty. The program ends with 0 after a game that was played to its end, with 2 when it met assertions on "
        "the way, and with 1 when it did not start or broke off.\n\n");

    for (const Headless_Option& option : Headless_Options) {
        text += std::format("  {:<28}{}", std::format("{} {}", option.name, option.value), option.help);

        for (size_t i = 0; i < option.value_names.size(); ++i) {
            text += std::format("{} {}", i == 0 ? ":" : ",", option.value_names[i]);
        }

        text += "\n";
    }

    Headless_Print(stdout, text);
}

template <typename T>
static bool Headless_ReadNumber(const std::string& text, T& number) {
    const char* const end = text.data() + text.size();
    const auto [position, error] = std::from_chars(text.data(), end, number);

    return error == std::errc() && position == end;
}

/* The value of an option that takes a number from 1 up to a highest one.
 */
static int32_t Headless_GetNumber(const Headless_Option& option, const std::string& value, const int32_t highest) {
    int32_t result{0};

    if (!Headless_ReadNumber(value, result) || result < 1 || result > highest) {
        Headless_RefuseStart(std::format("{} takes a number from 1 to {}, not \"{}\".", option.name, highest, value));
    }

    return result;
}

/* The value of an option that stands for a setting, as a number if it is one of the names or their numbers.
 */
static std::string Headless_GetSettingValue(const Headless_Option& option, const std::string& value) {
    std::string result(value);

    if (!option.value_names.empty()) {
        size_t index{option.value_names.size()};
        std::string names;

        if (!Headless_ReadNumber(value, index)) {
            index = option.value_names.size();
        }

        for (size_t i = 0; i < option.value_names.size(); ++i) {
            names += std::format("{}{}", i == 0 ? "" : ", ", option.value_names[i]);

            if (TextCase_IsEqual(value, option.value_names[i])) {
                index = i;
            }
        }

        if (index >= option.value_names.size()) {
            Headless_RefuseStart(std::format("{} takes one of {}, not \"{}\".", option.name, names, value));
        }

        result = std::to_string(index);
    }

    return result;
}

static void Headless_ReadOption(const Headless_Option& option, const std::string& value) {
    constexpr int32_t highest = std::numeric_limits<int32_t>::max();
    constexpr int32_t seconds_per_day = 24 * 60 * 60;

    if (!option.setting.empty()) {
        Headless_Settings.emplace_back(option.setting, Headless_GetSettingValue(option, value));

    } else if (option.name == "--computers") {
        const int32_t count = Headless_GetNumber(option, value, PLAYER_TEAM_MAX - 1);

        for (int32_t team = PLAYER_TEAM_RED; team < PLAYER_TEAM_MAX - 1; ++team) {
            Headless_Settings.emplace_back(menu_team_player_setting[team],
                                           std::to_string(team < count ? TEAM_TYPE_COMPUTER : TEAM_TYPE_NONE));
        }

    } else if (option.name == "--set") {
        const size_t position = value.find('=');

        if (position == std::string::npos) {
            Headless_RefuseStart(std::format("--set takes <setting>=<value>, not \"{}\".", value));
        }

        Headless_Settings.emplace_back(value.substr(0, position), value.substr(position + 1));

    } else if (option.name == "--ai-log") {
        Headless_Settings.emplace_back("log_file_debug", "1");

    } else if (option.name == "--load") {
        Headless_LoadSlot = Headless_GetNumber(option, value, highest);

    } else if (option.name == "--turns") {
        Headless_TurnLimit = Headless_GetNumber(option, value, highest);

    } else if (option.name == "--turn-time") {
        Headless_TurnTime = Headless_GetNumber(option, value, seconds_per_day);

    } else if (option.name == "--hang-minutes") {
        Headless_HangMinutes = Headless_GetNumber(option, value, highest);

    } else if (option.name == "--seed" && !Headless_ReadNumber(value, Headless_Seed)) {
        Headless_RefuseStart(std::format("--seed takes a number, not \"{}\".", value));
    }
}

static const Headless_Option* Headless_FindOption(const std::string_view name) {
    const Headless_Option* result{nullptr};

    for (const Headless_Option& option : Headless_Options) {
        if (option.name == name) {
            result = &option;
        }
    }

    return result;
}

/* Ends the watch and writes the last line, called when the program exits.
 */
static void Headless_Finish() {
    {
        const std::lock_guard<std::mutex> lock(Headless_WatchMutex);

        Headless_IsWatchEnding = true;
    }

    Headless_WatchEvent.notify_one();

    if (Headless_Watch.joinable()) {
        Headless_Watch.join();
    }

    const char* const reason =
        Headless_EndReason ? Headless_EndReason : (Headless_IsStarted ? "BROKEN OFF" : "NOT STARTED");

    Headless_Write(std::format("END {} turn {} tick {} seconds {} assertions {}\n", reason,
                               Headless_IsStarted ? GameManager_TurnCounter : 0, OrderLog_GetTick(),
                               Headless_GetSeconds(), Headless_AssertionCount.load()));
}

int Headless_GetExitCode() {
    int result{EXIT_SUCCESS};

    if (Headless_Active) {
        if (!Headless_EndReason) {
            result = EXIT_FAILURE;

        } else if (Headless_AssertionCount > 0) {
            result = Headless_ExitCodeAssertions;
        }
    }

    return result;
}

/* The size of the AI log in bytes, 0 if there is none.
 */
static uint64_t Headless_GetLogSize() {
    std::error_code ec;
    const uintmax_t size = std::filesystem::file_size(ResourceManager_FilePathGamePref / "ai_log.txt", ec);

    return ec ? 0 : size;
}

/* Turns the AI log on until the turn ends, unless it is on already or was too long in this turn.
 */
static bool Headless_LogRestOfTurn(const std::string_view reason) {
    const bool result = !AiLog_IsEnabled() && !Headless_IsLogFull;

    if (result) {
        AiLog_Open();

        Headless_IsTurnLogged = true;
        Headless_LogStart = 0;

        Headless_Write(
            std::format("{} turn {} tick {}: AI log on\n", reason, GameManager_TurnCounter, OrderLog_GetTick()));
    }

    return result;
}

/* Writes an assertion with its call stack and lets the game go on.
 */
static SDL_AssertState SDLCALL Headless_HandleAssertion(const SDL_AssertData* data, void* /* userdata */) {
    const uint32_t count = data->trigger_count;

    if (count <= Headless_LinesPerAssertion || count % 1000 == 0) {
        const std::string_view path(data->filename);
        std::string text = std::format("ASSERT turn {} tick {}: {} ({}:{}) #{}: {}\n", GameManager_TurnCounter,
                                       OrderLog_GetTick(), data->function, path.substr(path.find_last_of("/\\") + 1),
                                       data->linenum, count, data->condition);

        if (count <= Headless_StacksPerAssertion) {
            text += CrashReporter_DescribeStack(__builtin_return_address(0));
        }

        Headless_Write(text);
    }

    (void)Headless_LogRestOfTurn("LOG");

    return ++Headless_AssertionCount > Headless_AssertionLimit ? SDL_ASSERTION_ABORT : SDL_ASSERTION_IGNORE;
}

/* Opens headless.txt in the folder and puts the one of the last game aside, and its AI log.
 */
static void Headless_OpenFile() {
    const std::filesystem::path path = Headless_Folder / "headless.txt";
    std::error_code ec;

    std::filesystem::create_directories(Headless_Folder, ec);
    std::filesystem::rename(path, Headless_Folder / "headless.prev.txt", ec);
    std::filesystem::rename(Headless_Folder / "ai_log.txt", Headless_Folder / "ai_log.prev.txt", ec);

    Headless_File.open(path, std::ios::binary);

    if (!Headless_File) {
        Headless_RefuseStart(std::format("The file \"{}\" cannot be written.", path.string()));
    }
}

/* Leaves the machine to other programs and shows no error box of the system.
 */
static void Headless_InitProcess() {
#if defined(_WIN32)
    SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX | SEM_NOOPENFILEERRORBOX);
    _set_abort_behavior(0, _WRITE_ABORT_MSG | _CALL_REPORTFAULT);

    if (GetPriorityClass(GetCurrentProcess()) == NORMAL_PRIORITY_CLASS) {
        SetPriorityClass(GetCurrentProcess(), BELOW_NORMAL_PRIORITY_CLASS);
    }
#else
    if (getpriority(PRIO_PROCESS, 0) == 0) {
        (void)setpriority(PRIO_PROCESS, 0, 5);
    }
#endif /* defined(_WIN32) */
}

/* Finds the options and their values, which follow as the next argument or behind a '='. The result is empty or tells
 * the first mistake.
 */
static std::string Headless_ReadArguments(const int argc, char* argv[], Headless_Arguments& arguments) {
    std::string result;

    for (int index = 1; index < argc; ++index) {
        const std::string argument(argv[index]);
        const size_t position = argument.find('=');
        const Headless_Option* const option = Headless_FindOption(argument.substr(0, position));
        std::string value;
        std::string error;

        if (position != std::string::npos) {
            value = argument.substr(position + 1);

        } else if (option && !option->value.empty() && index + 1 < argc &&
                   !std::string_view(argv[index + 1]).starts_with("--")) {
            value = argv[++index];
        }

        if (!option) {
            error = std::format("There is no option \"{}\", --help lists them.", argument);

        } else {
            if (option->value.empty() != value.empty()) {
                error = std::format("{} takes {}.", option->name, option->value.empty() ? "no value" : option->value);
            }

            arguments.emplace_back(option, value);
        }

        if (result.empty()) {
            result = error;
        }
    }

    return result;
}

void Headless_Start(int argc, char* argv[]) {
    Headless_Arguments arguments;
    std::string error = Headless_ReadArguments(argc, argv, arguments);

    for (const auto& [option, value] : arguments) {
        if (option->name == "--help") {
            Headless_ShowHelp();

            std::exit(EXIT_SUCCESS);

        } else if (option->name == "--headless") {
            Headless_Active = true;
            Headless_Folder = value;
        }
    }

    if (Headless_Active) {
        std::filesystem::path player_folder;
        std::error_code ec;

        if (!Headless_Folder.empty()) {
            Headless_Folder = std::filesystem::absolute(Headless_Folder, ec).lexically_normal();

            if (ResourceManager_GetPrefPath(player_folder) &&
                std::filesystem::equivalent(Headless_Folder, player_folder, ec)) {
                error = std::format("\"{}\" is the player's own folder.", Headless_Folder.string());
                Headless_Folder.clear();
            }
        }

        if (Headless_Folder.empty()) {
            Headless_Print(stderr, error + "\n");

            std::exit(EXIT_FAILURE);
        }

        Headless_StartTime = std::chrono::steady_clock::now();
        Headless_Seed = std::time(nullptr);

        Headless_OpenFile();
        std::atexit(&Headless_Finish);

        if (!error.empty()) {
            Headless_RefuseStart(error);
        }

        for (const auto& [option, value] : arguments) {
            Headless_ReadOption(*option, value);
        }

        for (const auto& [option, value] : arguments) {
            if (Headless_LoadSlot > 0 && (!option->setting.empty() || option->name == "--computers")) {
                Headless_RefuseStart(std::format("{} is for a new game, a save has its own.", option->name));
            }
        }

        Headless_InitProcess();

        SDL_SetHintWithPriority(SDL_HINT_VIDEO_DRIVER, "dummy", SDL_HINT_OVERRIDE);
        SDL_SetHintWithPriority(SDL_HINT_RENDER_DRIVER, "software", SDL_HINT_OVERRIDE);
        SDL_SetAssertionHandler(&Headless_HandleAssertion, nullptr);
    }
}

void Headless_PrepareFolder() {
    if (Headless_Active) {
        const std::filesystem::path player_folder = ResourceManager_FilePathGamePref;
        const std::filesystem::path player_save = SaveLoad_GetFilePath(MISSION_CATEGORY_CUSTOM, Headless_LoadSlot);
        const std::filesystem::path settings = Headless_Folder / "settings.json";
        const bool has_player_folder = !player_folder.empty();
        std::error_code ec;

        ResourceManager_FilePathGamePref = Headless_Folder;

        Headless_HasOwnSettings = std::filesystem::exists(settings, ec);

        if (!Headless_HasOwnSettings && has_player_folder) {
            std::filesystem::copy_file(player_folder / "settings.json", settings, ec);
        }

        if (Headless_LoadSlot > 0 && has_player_folder &&
            !std::filesystem::exists(SaveLoad_GetFilePath(MISSION_CATEGORY_CUSTOM, Headless_LoadSlot), ec)) {
            std::filesystem::copy_file(player_save, Headless_Folder / player_save.filename(), ec);
        }
    }
}

/* Sets a setting of the command line, which has to hold what the schema of settings.json asks for.
 */
static void Headless_SetSetting(Settings& settings, const nlohmann::json& schema, const std::string& key,
                                const std::string& text) {
    nlohmann::json rule;
    nlohmann::json value(text);
    int32_t number{0};

    for (const nlohmann::json& section : schema.at("properties").at("settings").at("properties")) {
        const auto it = section.at("properties").find(key);

        if (it != section.at("properties").end()) {
            rule = *it;
        }
    }

    if (rule.is_null()) {
        Headless_RefuseStart(std::format("There is no setting \"{}\".", key));
    }

    const bool is_number = Headless_ReadNumber(text, number);

    if (rule.at("type") == "integer" && is_number) {
        value = number;
    }

    try {
        nlohmann::json_schema::json_validator validator;

        validator.set_root_schema(rule);
        validator.validate(value);

    } catch (const std::exception&) {
        Headless_RefuseStart(std::format("The setting {} cannot be \"{}\", its rule is {}.", key, text, rule.dump()));
    }

    if (value.is_number()) {
        settings.SetNumericValue(key, number);

    } else {
        settings.SetStringValue(key, text);
    }
}

void Headless_ApplySettings() {
    if (Headless_Active) {
        const auto settings = ResourceManager_GetSettings();
        const nlohmann::json schema = nlohmann::json::parse(ResourceManager_ReadEncodedResource(SC_SCHES));
        int32_t computers{0};

        for (int32_t team = PLAYER_TEAM_RED; team < PLAYER_TEAM_MAX - 1 && !Headless_HasOwnSettings; ++team) {
            if (settings->GetNumericValue(menu_team_player_setting[team]) != TEAM_TYPE_NONE) {
                settings->SetNumericValue(menu_team_player_setting[team], TEAM_TYPE_COMPUTER);
            }
        }

        for (const auto& [key, value] : Headless_ModeSettings) {
            settings->SetNumericValue(key, value);
        }

        for (const auto& [key, value] : Headless_Settings) {
            Headless_SetSetting(*settings, schema, key, value);
        }

        // the options menu does this before a new game, and the command line may have other plans for some of them
        menu_update_resource_levels();

        for (const auto& [key, value] : Headless_Settings) {
            Headless_SetSetting(*settings, schema, key, value);
        }

        for (int32_t team = PLAYER_TEAM_RED; team < PLAYER_TEAM_MAX - 1; ++team) {
            const int32_t team_type = settings->GetNumericValue(menu_team_player_setting[team]);

            if (team_type == TEAM_TYPE_COMPUTER) {
                ++computers;

            } else if (team_type != TEAM_TYPE_NONE && Headless_LoadSlot == 0) {
                Headless_RefuseStart(
                    std::format("The setting {} is {}, a hidden game has only computers, {}, and empty "
                                "seats, {}.",
                                menu_team_player_setting[team], team_type, static_cast<int32_t>(TEAM_TYPE_COMPUTER),
                                static_cast<int32_t>(TEAM_TYPE_NONE)));
            }
        }

        if (computers == 0 && Headless_LoadSlot == 0) {
            Headless_RefuseStart("All seats are empty, --computers fills them.");
        }

        if (!settings->Save()) {
            Headless_RefuseStart(std::format("The settings cannot be written to \"{}\".", Headless_Folder.string()));
        }
    }
}

uint32_t Headless_GetSeed(const uint32_t seed) { return Headless_Active ? Headless_Seed : seed; }

/* The memory of the program in MB, 0 where it is not known.
 */
static uint32_t Headless_GetMemory() {
    uint64_t result{0};

#if defined(_WIN32)
    PROCESS_MEMORY_COUNTERS memory{};

    if (GetProcessMemoryInfo(GetCurrentProcess(), &memory, sizeof(memory))) {
        result = memory.WorkingSetSize;
    }
#elif defined(__linux__)
    std::ifstream file("/proc/self/statm");
    uint64_t pages{0};

    // all pages, then those in memory
    file >> pages >> result;
    result *= sysconf(_SC_PAGESIZE);
#endif /* defined(_WIN32) */

    return result >> 20;
}

static void Headless_CountUnits(SmartList<UnitInfo>& units, int32_t (&all)[PLAYER_TEAM_MAX],
                                int32_t (&armed)[PLAYER_TEAM_MAX]) {
    for (auto it = units.Begin(), it_end = units.End(); it != it_end; ++it) {
        ++all[(*it).team];

        if ((*it).GetBaseValues() && (*it).GetBaseValues()->GetAttribute(ATTRIB_ATTACK) > 0) {
            ++armed[(*it).team];
        }
    }
}

static std::string Headless_DescribeTeams(const int32_t turn, const WinLoss_Status& status) {
    int32_t mobile[PLAYER_TEAM_MAX]{};
    int32_t mobile_armed[PLAYER_TEAM_MAX]{};
    int32_t buildings[PLAYER_TEAM_MAX]{};
    int32_t buildings_armed[PLAYER_TEAM_MAX]{};
    std::string result;

    Headless_CountUnits(UnitsManager_MobileLandSeaUnits, mobile, mobile_armed);
    Headless_CountUnits(UnitsManager_MobileAirUnits, mobile, mobile_armed);
    Headless_CountUnits(UnitsManager_StationaryUnits, buildings, buildings_armed);

    result = std::format("TURN {} s {} tick {} MB {}", turn, Headless_GetSeconds(), OrderLog_GetTick(),
                         Headless_GetMemory());

    for (int32_t team = PLAYER_TEAM_RED; team < PLAYER_TEAM_MAX - 1; ++team) {
        const CTInfo& team_info = UnitsManager_TeamInfo[team];

        if (team_info.team_type != TEAM_TYPE_NONE) {
            result += std::format(" | {}: t{} s{} m{}/{} b{}/{} p{}", team, team_info.team_type,
                                  status.team_status[team], mobile_armed[team], mobile[team], buildings_armed[team],
                                  buildings[team], team_info.team_points);
        }
    }

    result += std::format(" | in play {} of {}\n", status.teams_in_play, status.teams_total);

    return result;
}

static std::string Headless_DescribeEconomy(const int32_t turn, const uint16_t team) {
    Headless_Plants plants[]{
        {LIGHTPLT, "light"}, {LANDPLT, "heavy"}, {AIRPLT, "air"}, {SHIPYARD, "ship"}, {TRAINHAL, "hall"}};
    Headless_Builders builders[]{{CONSTRCT, "con"}, {ENGINEER, "eng"}};
    const int32_t factor = Cargo_GetMiningFactor(team);
    Cargo stock;
    Cargo capacity;
    Cargo yield;
    int32_t raw_yield_max{0};
    int32_t raw_use{0};
    int32_t raw_use_full{0};
    int32_t mining_stations{0};
    std::string result;

    for (auto it = UnitsManager_StationaryUnits.Begin(), it_end = UnitsManager_StationaryUnits.End(); it != it_end;
         ++it) {
        if ((*it).team == team && (*it).hits > 0) {
            const ResourceID type = (*it).GetUnitType();
            const int32_t storage = (*it).GetBaseValues()->GetAttribute(ATTRIB_STORAGE);

            switch (ResourceManager_GetUnit(type).GetCargoType()) {
                case Unit::CargoType::CARGO_TYPE_RAW: {
                    stock.raw += (*it).storage;
                    capacity.raw += storage;
                } break;

                case Unit::CargoType::CARGO_TYPE_FUEL: {
                    stock.fuel += (*it).storage;
                    capacity.fuel += storage;
                } break;

                case Unit::CargoType::CARGO_TYPE_GOLD: {
                    stock.gold += (*it).storage;
                    capacity.gold += storage;
                } break;

                default: {
                } break;
            }

            if (type == MININGST) {
                ++mining_stations;
                yield.raw += (*it).raw_mining * factor / 4;
                yield.fuel += (*it).fuel_mining * factor / 4;
                yield.gold += (*it).gold_mining * factor / 4;
                raw_yield_max += std::min<int32_t>((*it).raw_mining_max, 16) * factor / 4;
            }

            for (Headless_Plants& plant : plants) {
                if (plant.type == type) {
                    ++plant.count;
                    raw_use_full += Cargo_GetRawConsumptionRate(type, 1);

                    if ((*it).GetOrder() == ORDER_BUILD && (*it).GetOrderState() == ORDER_STATE_UNIT_READY) {
                        ++plant.ready;

                    } else if ((*it).GetOrder() == ORDER_BUILD) {
                        ++plant.building;
                        raw_use += Cargo_GetRawConsumptionRate(type, (*it).GetBuildRate());

                    } else if ((*it).GetOrder() == ORDER_AWAIT) {
                        ++plant.idle;
                    }
                }
            }
        }
    }

    for (auto it = TaskManager.GetTaskList().Begin(), it_end = TaskManager.GetTaskList().End(); it != it_end; ++it) {
        if ((*it).GetTeam() == team &&
            ((*it).GetType() == TaskType_TaskCreateUnit || (*it).GetType() == TaskType_TaskCreateBuilding)) {
            TaskCreate* const order = dynamic_cast<TaskCreate*>(it->Get());

            for (Headless_Plants& plant : plants) {
                if ((*it).GetType() == TaskType_TaskCreateBuilding) {
                    if (order->GetUnitType() == plant.type) {
                        ++plant.projects;
                        plant.staffed += order->GetBuilder() ? 1 : 0;
                    }

                } else if (AiPlayer_Teams[team].GetBuilderType(order->GetUnitType()) == plant.type &&
                           !order->IsActivelyBuilding() && order->IsNeeded()) {
                    ++plant.waiting;
                }
            }
        }
    }

    for (auto it = UnitsManager_MobileLandSeaUnits.Begin(), it_end = UnitsManager_MobileLandSeaUnits.End();
         it != it_end; ++it) {
        for (Headless_Builders& builder : builders) {
            if ((*it).team == team && (*it).GetUnitType() == builder.type && (*it).hits > 0) {
                ++builder.count;
                builder.building += (*it).GetOrder() == ORDER_BUILD ? 1 : 0;
                builder.idle += (*it).GetTask() ? 0 : 1;
            }
        }
    }

    result = std::format("ECO {} {} raw {}/{} y{}/{} u{}/{} fuel {}/{} y{} gold {}/{} y{} mines {}", turn, team,
                         stock.raw, capacity.raw, yield.raw, raw_yield_max, raw_use, raw_use_full, stock.fuel,
                         capacity.fuel, yield.fuel, stock.gold, capacity.gold, yield.gold, mining_stations);

    for (const Headless_Plants& plant : plants) {
        result += std::format(" | {} {} b{} r{} i{} w{} p{}/{}", plant.name, plant.count, plant.building, plant.ready,
                              plant.idle, plant.waiting, plant.projects, plant.staffed);
    }

    result += " |";

    for (const Headless_Builders& builder : builders) {
        result += std::format(" {} {} b{} i{}", builder.name, builder.count, builder.building, builder.idle);
    }

    result += "\n";

    return result;
}

static void Headless_CountTasks(SmartList<UnitInfo>& units, const uint16_t team,
                                std::map<std::string_view, int32_t>& counts) {
    for (auto it = units.Begin(), it_end = units.End(); it != it_end; ++it) {
        if ((*it).team == team && (*it).hits > 0 && (*it).GetBaseValues()->GetAttribute(ATTRIB_ATTACK) > 0) {
            Task* const root = Task_GetRoot((*it).GetTask());

            ++counts[root ? Task_GetName(root) : "none"];
        }
    }
}

static std::string Headless_DescribeTasks(const int32_t turn, const uint16_t team) {
    std::map<std::string_view, int32_t> counts;
    std::string result = std::format("USE {} {}", turn, team);

    Headless_CountTasks(UnitsManager_MobileLandSeaUnits, team, counts);
    Headless_CountTasks(UnitsManager_MobileAirUnits, team, counts);

    for (const auto& [name, count] : counts) {
        result += std::format(" {}={}", name, count);
    }

    result += "\n";

    return result;
}

/* Whether the turn or the score that the game was set up for is reached.
 */
static bool Headless_IsVictoryLimitReached(const int32_t turn) {
    bool result{false};

    if (ini_setting_victory_type == VICTORY_TYPE_DURATION) {
        result = turn >= ini_setting_victory_limit;

    } else if (ini_setting_victory_type == VICTORY_TYPE_SCORE) {
        for (int32_t team = PLAYER_TEAM_RED; team < PLAYER_TEAM_MAX - 1; ++team) {
            result |= UnitsManager_TeamInfo[team].team_type != TEAM_TYPE_NONE &&
                      static_cast<int32_t>(UnitsManager_TeamInfo[team].team_points) >= ini_setting_victory_limit;
        }
    }

    return result;
}

bool Headless_FinishTurn(const int32_t turn) {
    const WinLoss_Status status = WinLoss_EvaluateStatus(turn);
    std::string text;

    if (Headless_IsTurnLogged.exchange(false)) {
        AiLog_Close();
    }

    Headless_LogStart = Headless_GetLogSize();
    Headless_IsLogFull = false;

    if (Headless_FirstTurn < 0) {
        Headless_FirstTurn = turn;
    }

    if (GameManager_TurnTimerValue == 0) {
        text += std::format("OUT turn {} tick {}\n", turn, OrderLog_GetTick());
    }

    text += Headless_DescribeTeams(turn, status);

    for (int32_t team = PLAYER_TEAM_RED; team < PLAYER_TEAM_MAX - 1; ++team) {
        if (UnitsManager_TeamInfo[team].team_type == TEAM_TYPE_COMPUTER &&
            status.team_status[team] != VICTORY_STATE_LOST) {
            text += Headless_DescribeEconomy(turn, team);
            text += Headless_DescribeTasks(turn, team);
        }
    }

    Headless_Write(text);

    Headless_LastTurnSeconds = Headless_GetSeconds();
    Headless_LastTurnTick = OrderLog_GetTick();
    Headless_LastTurn = turn;

    if (status.teams_in_play == 0) {
        Headless_EndReason = "NOBODY LEFT";

    } else if (status.teams_in_play == 1 && status.teams_total > 1) {
        Headless_EndReason = "WON";

    } else if (Headless_IsVictoryLimitReached(turn)) {
        Headless_EndReason = "GAME LIMIT";

    } else if (Headless_TurnLimit > 0 && turn - Headless_FirstTurn + 1 >= Headless_TurnLimit) {
        Headless_EndReason = "LIMIT";
    }

    return Headless_EndReason != nullptr;
}

/* Looks at the game once per second and reports a turn that is unusually long or does not end.
 */
static void Headless_WatchTurns() {
    std::unique_lock<std::mutex> lock(Headless_WatchMutex);
    int32_t reported_turn{-1};
    int32_t busy_seconds{0};
    int32_t busy_logs{0};
    uint32_t last_tick{0};

    while (!Headless_IsWatchEnding) {
        const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(1);

        while (!Headless_IsWatchEnding && Headless_WatchEvent.wait_until(lock, deadline) != std::cv_status::timeout) {
        }

        const uint32_t tick = OrderLog_GetTick();
        const int64_t seconds = Headless_GetSeconds();

        // before the log goes on below, as the writer thread needs a moment to put an old one aside
        if (AiLog_IsEnabled() && Headless_GetLogSize() > Headless_LogStart + Headless_LogLimit) {
            Headless_IsLogFull = true;

            AiLog_Close();

            Headless_Write(std::format("LOG turn {} tick {}: AI log off after {} MB in one turn\n",
                                       GameManager_TurnCounter, tick, Headless_LogLimit / 1'000'000));
        }

        busy_seconds = (tick > last_tick && tick - last_tick <= Headless_BusyTicks) ? busy_seconds + 1 : 0;
        last_tick = tick;

        if (Headless_LastTurn > 0 && busy_seconds >= Headless_BusySeconds && busy_logs < Headless_BusyLogs &&
            Headless_LogRestOfTurn("BUSY")) {
            ++busy_logs;
            busy_seconds = 0;
        }

        if (Headless_LastTurn > 0 && tick > Headless_LastTurnTick + Headless_LongTurnTicks) {
            (void)Headless_LogRestOfTurn("LONG");
        }

        if (seconds - Headless_LastTurnSeconds > int64_t{Headless_HangMinutes} * 60 &&
            reported_turn != Headless_LastTurn) {
            reported_turn = Headless_LastTurn;

            Headless_Write(std::format("HANG turn {} tick {} seconds {}\n", GameManager_TurnCounter, tick, seconds));
        }
    }
}

/* Loads the save as the load menu does. The result is empty or tells what is wrong with it.
 */
static std::string Headless_LoadSave() {
    SaveFileInfo save;
    std::string result;

    if (SaveLoad_GetSaveFileInfo(MISSION_CATEGORY_CUSTOM, Headless_LoadSlot, save, true) &&
        SaveLoad_LoadSlotMission(MISSION_CATEGORY_CUSTOM, Headless_LoadSlot)) {
        for (int32_t team = PLAYER_TEAM_RED; team < PLAYER_TEAM_MAX - 1; ++team) {
            if (save.team_type[team] == TEAM_TYPE_PLAYER || save.team_type[team] == TEAM_TYPE_REMOTE) {
                result =
                    std::format("Team {} of the save is played by a person, a hidden game has only computers.", team);
            }
        }

        ResourceManager_GetSettings()->SetNumericValue("game_file_number", Headless_LoadSlot);

    } else {
        result = std::format("The save \"{}\" cannot be loaded.",
                             SaveLoad_GetFilePath(MISSION_CATEGORY_CUSTOM, Headless_LoadSlot).string());
    }

    return result;
}

void Headless_Play() {
    const auto settings = ResourceManager_GetSettings();
    std::string error;

    // the main menu does this before a game
    Randomizer_SetSeed(Headless_Seed);
    ini_setting_victory_type = settings->GetNumericValue("victory_type");
    ini_setting_victory_limit = settings->GetNumericValue("victory_limit");

    if (Headless_LoadSlot > 0) {
        error = Headless_LoadSave();

    } else if (!ResourceManager_GetMissionManager()->LoadMission(MISSION_CATEGORY_CUSTOM, "MISSION_CATEGORY_CUSTOM")) {
        error = "The mission of a custom game cannot be loaded.";
    }

    if (error.empty()) {
        const int32_t world = settings->GetNumericValue("world");

        Headless_Write(std::format("START seed {} load {} world {} {} pid {}\n", Headless_Seed, Headless_LoadSlot,
                                   world, ResourceManager_GetResourceID(static_cast<ResourceID>(SNOW_1 + world)),
                                   getpid()));

        Headless_IsStarted = true;
        Headless_Watch = std::thread(&Headless_WatchTurns);

        GameManager_PlayScenarioIntro = false;

        if (Headless_TurnTime > 0) {
            GameManager_DemoTurnTime = Headless_TurnTime;
        }

        WindowManager_ClearWindow();
        GameManager_GameLoop(Headless_LoadSlot > 0 ? GAME_STATE_10_LOAD_GAME : GAME_STATE_6_GAME_SETUP);

    } else {
        Headless_ReportMessage(error);
    }

    ResourceManager_Exit();
}

#endif /* !defined(NDEBUG) */
