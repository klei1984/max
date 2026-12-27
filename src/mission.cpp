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

#include "mission.hpp"

#include <SDL3/SDL.h>

#include <algorithm>
#include <fstream>
#include <nlohmann/json-schema.hpp>
#include <nlohmann/json.hpp>
#include <sstream>
#include <stdexcept>

#include "language.hpp"
#include "rpk/rpk_encoding.hpp"
#include "scripter.hpp"
#include "sha2.h"

using json = nlohmann::json;
using validator = nlohmann::json_schema::json_validator;

struct Resource {
    std::vector<std::filesystem::path> file;
    std::vector<ResourceID> id;
};

struct Media {
    Resource resource;
    std::string copyright;
    std::string license;
};

struct VideoLang {
    std::unordered_map<std::string, Media> languages;
};

struct ScriptBlock {
    ResourceID script;
};

struct StoryBlock {
    std::optional<Media> background;
    std::optional<std::unordered_map<std::string, Media>> video;
    std::optional<Media> music;
};

struct GameEventMessage {
    std::unordered_map<std::string, Media> voice;
};

struct GameEvent {
    size_t turn;
    Resource resource;
    struct {
        std::string type;
        std::string id;
    } target;
    GameEventMessage message;
    bool log;
};

struct MusicTrack {
    Media music;
};

struct GameMusic {
    bool shuffle;
    std::vector<MusicTrack> tracks;
};

struct MissionObject {
    std::string script;
    std::string id;
    std::string author;
    std::string copyright;
    std::string license;
    MissionCategory category;
    std::filesystem::path mission;
    std::vector<std::string> hash;
    std::unordered_map<std::string, std::string> texts;
    std::optional<StoryBlock> intro;
    std::optional<StoryBlock> victory;
    std::optional<StoryBlock> defeat;
    std::optional<ScriptBlock> winloss_conditions;
    std::optional<ScriptBlock> game_rules;
    std::optional<std::vector<GameEvent>> game_events;
    std::optional<GameMusic> game_music;
};

static constexpr const char* Mission_TextItems[] = {"title", "description", "intro", "victory", "defeat"};

/* Throws an error if the script does not match the schema.
 */
static void Mission_Validate(const json& script, const ResourceID schema) {
    validator validator;

    validator.set_root_schema(json::parse(ResourceManager_ReadEncodedResource(schema)));
    validator.validate(script);
}

static inline Mission::ResourceType Mission_GetOptionalMedia(const std::optional<Media>& media) {
    Mission::ResourceType resource;

    if (media.has_value()) {
        if (media.value().resource.file.empty()) {
            resource = media.value().resource.id;

        } else {
            resource = media.value().resource.file;
        }

    } else {
        resource = std::vector<ResourceID>{INVALID_ID};
    }

    return resource;
}

static inline Mission::ResourceType Mission_GetOptionalMedia(
    const std::optional<std::unordered_map<std::string, Media>>& media, const std::string& language) {
    Mission::ResourceType resource;

    if (media.has_value()) {
        auto it = media.value().find(language);
        auto& m = (it != media.value().end()) ? it->second : media.value().at("en");

        if (m.resource.file.empty()) {
            resource = m.resource.id;

        } else {
            resource = m.resource.file;
        }

    } else {
        resource = std::vector<ResourceID>{INVALID_ID};
    }

    return resource;
}

static inline bool Mission_GetOptionalStory(Mission::Story& story, const std::optional<StoryBlock>& story_block,
                                            const std::string& text) {
    if (!story_block.has_value()) {
        return false;
    }

    story.text = text;

    story.background = Mission_GetOptionalMedia(story_block.value().background);
    story.video = Mission_GetOptionalMedia(story_block.value().video,
                                           Language_GetSubtag(ResourceManager_GetLanguages().GetLanguage()));
    story.music = Mission_GetOptionalMedia(story_block.value().music);

    return true;
}

static inline void Mission_ProcessCategory(const json& j, MissionObject& m) {
    const std::unordered_map<std::string, MissionCategory> map = {
        {"Custom", MISSION_CATEGORY_CUSTOM},
        {"Training", MISSION_CATEGORY_TRAINING},
        {"Campaign", MISSION_CATEGORY_CAMPAIGN},
        {"Hot-seat", MISSION_CATEGORY_HOT_SEAT},
        {"Multiplayer", MISSION_CATEGORY_MULTI},
        {"Demo", MISSION_CATEGORY_DEMO},
        {"Single Player Scenario", MISSION_CATEGORY_SCENARIO},
        {"Multiplayer Scenario", MISSION_CATEGORY_MULTI_PLAYER_SCENARIO}};

    std::string category;

    j.at("category").get_to(category);

    auto it = map.find(category);

    if (it == map.end()) {
        throw std::runtime_error((std::string("Invalid mission category: ") + category).c_str());
    }

    m.category = it->second;
}

[[nodiscard]] std::string Mission::Mission_Sha256(const std::filesystem::path& path) {
    constexpr size_t BLOCK_SIZE = 4096;

    uint8_t buffer[BLOCK_SIZE];
    uint8_t digest[SHA256_DIGEST_SIZE];
    sha256_ctx ctx;

    std::ifstream file(path, std::ios::binary);

    if (!file.is_open()) {
        throw std::runtime_error("Cannot open mission file");
    }

    sha256_init(&ctx);

    while (file) {
        file.read(reinterpret_cast<char*>(buffer), BLOCK_SIZE);

        std::streamsize bytes_read = file.gcount();

        if (bytes_read > 0) {
            sha256_update(&ctx, buffer, static_cast<size_t>(bytes_read));
        }
    }

    sha256_final(&ctx, digest);

    std::ostringstream hex;

    hex << std::hex << std::setfill('0');

    for (size_t i = 0; i < SHA256_DIGEST_SIZE; ++i) {
        hex << std::setw(2) << static_cast<int>(digest[i]);
    }

    return hex.str();
}

static inline bool Mission_IsWithinBasePath(const std::filesystem::path& base_path,
                                            const std::filesystem::path& media_path, std::filesystem::path& path) {
    try {
        const auto normalized_base_path = std::filesystem::weakly_canonical(base_path);
        const auto normalized_media_path = media_path.lexically_normal();
        const auto combined_path = normalized_base_path / normalized_media_path;
        const auto normalized_combined_path = std::filesystem::weakly_canonical(combined_path);
        const auto relative_media_path = std::filesystem::relative(normalized_combined_path, normalized_base_path);

        if (relative_media_path.empty()) {
            return false;
        }

        auto it = relative_media_path.begin();

        if (it != relative_media_path.end() && *it == "..") {
            return false;
        }

        path = normalized_combined_path;

        return true;

    } catch (const std::filesystem::filesystem_error&) {
        return false;
    }
}

static inline bool Mission_TestMissionFile(const std::filesystem::path& path, const std::vector<std::string>& hashes) {
    return std::filesystem::exists(path) && std::filesystem::is_regular_file(path) &&
           std::find(hashes.begin(), hashes.end(), Mission::Mission_Sha256(path)) != hashes.end();
}

static inline bool Mission_TestMediaFile(const std::filesystem::path& path) {
    return std::filesystem::exists(path) && std::filesystem::is_regular_file(path);
}

static void Mission_ProcessMission(const json& j, MissionObject& m) {
    std::string file;
    std::vector<std::string> hash;
    std::filesystem::path path;

    if (m.category == MISSION_CATEGORY_CUSTOM) {
        m.hash.push_back("MISSION_CATEGORY_CUSTOM");

        return;

    } else if (m.category == MISSION_CATEGORY_HOT_SEAT) {
        m.hash.push_back("MISSION_CATEGORY_HOT_SEAT");

        return;

    } else if (m.category == MISSION_CATEGORY_MULTI) {
        m.hash.push_back("MISSION_CATEGORY_MULTI");

        return;
    }

    j.at("mission").get_to(file);
    j.at("hash").get_to(hash);

    if ((Mission_IsWithinBasePath(ResourceManager_FilePathGameData, ResourceManager_StringToLowerCase(file), path) ||
         Mission_IsWithinBasePath(ResourceManager_FilePathGameData, ResourceManager_StringToUpperCase(file), path)) &&
        Mission_TestMissionFile(path, hash)) {
        m.mission = path;
        m.hash = hash;

    } else {
        if ((Mission_IsWithinBasePath(ResourceManager_FilePathGameBase, ResourceManager_StringToLowerCase(file),
                                      path) ||
             Mission_IsWithinBasePath(ResourceManager_FilePathGameBase, ResourceManager_StringToUpperCase(file),
                                      path)) &&
            Mission_TestMissionFile(path, hash)) {
            m.mission = path;
            m.hash = hash;

        } else {
            if ((Mission_IsWithinBasePath(ResourceManager_FilePathGamePref, ResourceManager_StringToLowerCase(file),
                                          path) ||
                 Mission_IsWithinBasePath(ResourceManager_FilePathGamePref, ResourceManager_StringToUpperCase(file),
                                          path)) &&
                Mission_TestMissionFile(path, hash)) {
                m.mission = path;
                m.hash = hash;

            } else {
                throw std::runtime_error((std::string("Invalid mission file: ") + file).c_str());
            }
        }
    }
}

void from_json(const json& j, ScriptBlock& m) {
    std::string error;

    m.script = Scripter::FindScript(j.get<std::string>(), &error);

    if (m.script == INVALID_ID) {
        throw std::runtime_error(error);
    }
}

void from_json(const json& j, Resource& m) {
    if (j.contains("file")) {
        std::vector<std::string> files;
        std::filesystem::path path;

        m.id = std::vector<ResourceID>{INVALID_ID};

        j.at("file").get_to(files);

        for (const auto& file : files) {
            if (Mission_IsWithinBasePath(ResourceManager_FilePathGameData, file, path) && Mission_TestMediaFile(path)) {
                m.file.push_back(path);

            } else {
                if (Mission_IsWithinBasePath(ResourceManager_FilePathGameBase, file, path) &&
                    Mission_TestMediaFile(path)) {
                    m.file.push_back(path);

                } else {
                    if (Mission_IsWithinBasePath(ResourceManager_FilePathGamePref, file, path) &&
                        Mission_TestMediaFile(path)) {
                        m.file.push_back(path);

                    } else {
                        throw std::runtime_error((std::string("Invalid media files: ") + file).c_str());
                    }
                }
            }
        }

        if (m.file.size() == 0) {
            throw std::runtime_error("No valid media files found.");
        }

    } else if (j.contains("id")) {
        std::vector<std::string> ids;

        j.at("id").get_to(ids);

        for (const auto& id : ids) {
            const auto resource_id = ResourceManager_GetResourceID(id);

            if (resource_id != INVALID_ID) {
                m.id.push_back(resource_id);

            } else {
                throw std::runtime_error((std::string("Invalid media resource: ") + id).c_str());
            }
        }

        if (m.id.size() == 0) {
            throw std::runtime_error("No valid media resource found.");
        }

    } else {
        throw std::runtime_error("No valid media type found.");
    }
}

void from_json(const json& j, Media& m) {
    m.resource = j.at("resource").get<Resource>();
    j.at("copyright").get_to(m.copyright);
    j.at("license").get_to(m.license);
}

void from_json(const json& j, StoryBlock& m) {
    if (j.contains("background")) {
        m.background = j.at("background").get<Media>();
    }

    if (j.contains("video")) {
        m.video = j.at("video").get<std::unordered_map<std::string, Media>>();
    }

    if (j.contains("music")) {
        m.music = j.at("music").get<Media>();
    }
}

void from_json(const json& j, MissionObject& m) {
    m.id = j.value("id", std::string());

    j.at("author").get_to(m.author);
    j.at("copyright").get_to(m.copyright);
    j.at("license").get_to(m.license);

    Mission_ProcessCategory(j, m);
    Mission_ProcessMission(j, m);

    if (j.contains("intro")) {
        m.intro = j.at("intro").get<StoryBlock>();
    }

    if (j.contains("victory")) {
        m.victory = j.at("victory").get<StoryBlock>();
    }

    if (j.contains("defeat")) {
        m.defeat = j.at("defeat").get<StoryBlock>();
    }

    if (j.contains("winloss_conditions")) {
        m.winloss_conditions = j.at("winloss_conditions").get<ScriptBlock>();
    }

    if (j.contains("game_rules")) {
        m.game_rules = j.at("game_rules").get<ScriptBlock>();
    }
}

Mission::Mission() : m_mission(std::make_unique<MissionObject>()) {}

Mission::Mission(const Mission& other) : m_mission(std::make_unique<MissionObject>(*other.m_mission)) {}

Mission::~Mission() {}

/* A text in the active language, or in the first of its fallbacks that has it.
 */
std::string Mission::GetText(const std::string& item) const {
    const Languages& languages = ResourceManager_GetLanguages();
    std::string result;

    if (HasTexts()) {
        for (const std::string& tag : languages.GetChain(languages.GetLanguage())) {
            const auto it = m_mission->texts.find(tag + "/" + item);

            if (result.empty() && it != m_mission->texts.end()) {
                result = it->second;
            }
        }

    } else {
        result = languages.GetText("mission/" + m_mission->id + "/" + item);
    }

    return result;
}

bool Mission::HasTexts() const { return !m_mission->texts.empty(); }

void Mission::CopyTexts(const Mission& other) { m_mission->texts = other.m_mission->texts; }

std::string Mission::GetId() const { return m_mission->id; }

std::string Mission::GetTitle() const { return GetText("title"); }

MissionCategory Mission::GetCategory() const { return m_mission->category; }

std::string Mission::GetDescription() const { return GetText("description"); }

std::filesystem::path Mission::GetMission() const { return m_mission->mission; }

bool Mission::SetMission(std::filesystem::path path) {
    bool result;

    if (std::filesystem::exists(path) && std::filesystem::is_regular_file(path)) {
        m_mission->mission = path;
        result = true;

    } else {
        result = false;
    }

    return result;
}

bool Mission::HasIntroInfo() const { return m_mission->intro.has_value(); }

bool Mission::GetIntroInfo(Story& story) const {
    return Mission_GetOptionalStory(story, m_mission->intro, GetText("intro"));
}

bool Mission::HasVictoryInfo() const { return m_mission->victory.has_value(); }

bool Mission::GetVictoryInfo(Story& story) const {
    return Mission_GetOptionalStory(story, m_mission->victory, GetText("victory"));
}

bool Mission::HasDefeatInfo() const { return m_mission->defeat.has_value(); }

bool Mission::GetDefeatInfo(Story& story) const {
    return Mission_GetOptionalStory(story, m_mission->defeat, GetText("defeat"));
}

bool Mission::HasWinLossConditions() const { return m_mission->winloss_conditions.has_value(); }

ResourceID Mission::GetWinLossConditions() const {
    return (m_mission->winloss_conditions.has_value()) ? m_mission->winloss_conditions.value().script : INVALID_ID;
}

bool Mission::HasGameRules() const { return m_mission->game_rules.has_value(); }

std::string Mission::GetScript() const { return m_mission->script; }

std::unique_ptr<std::vector<uint8_t>> Mission::GetBinaryScript() const {
    auto buffer = std::make_unique<std::vector<uint8_t>>(m_mission->script.begin(), m_mission->script.end());

    Rpk::Encode(buffer->data(), buffer->size());

    return buffer;
}

ResourceID Mission::GetGameRules() const {
    return (m_mission->game_rules.has_value()) ? m_mission->game_rules.value().script : INVALID_ID;
}

bool Mission::LoadScript(const std::string& script, const bool needs_check) {
    bool result{false};

    try {
        const json jscript = json::parse(script);

        if (needs_check) {
            Mission_Validate(jscript, SC_SCHEM);
        }

        *m_mission = jscript.get<MissionObject>();

        m_mission->script = jscript.dump();

        result = true;

    } catch (const std::exception& e) {
        SDL_Log("JSON parse error: %s.", e.what());
    }

    return result;
}

/* Reads the texts beside a mission file, one file for each language.
 */
bool Mission::LoadTexts(const std::filesystem::path& path) {
    const std::string suffix = "." + path.filename().string();
    const std::string& base_tag = ResourceManager_GetLanguages().GetIndex().front().tag;

    for (const auto& entry : std::filesystem::directory_iterator(path.parent_path())) {
        const std::string name = entry.path().filename().string();

        if (entry.is_regular_file() && name.ends_with(suffix)) {
            const std::string tag = name.substr(0, name.size() - suffix.size());

            try {
                std::ifstream fs(entry.path());
                const json texts = json::parse(fs);

                Mission_Validate(texts, SC_SCHMT);

                if (texts.at("tag") != tag || texts.at("id") != m_mission->id) {
                    throw std::runtime_error("the tag differs from the file name, or the id from the mission");
                }

                for (const char* const item : Mission_TextItems) {
                    if (texts.contains(item)) {
                        m_mission->texts[tag + "/" + item] = texts.at(item).get<std::string>();
                    }
                }

            } catch (const std::exception& e) {
                SDL_Log("Invalid mission texts in %s: %s.", entry.path().string().c_str(), e.what());
            }
        }
    }

    const bool result = m_mission->texts.contains(base_tag + "/title");

    if (!result) {
        SDL_Log("The mission %s lacks its texts, which belong in %s%s.", path.string().c_str(), base_tag.c_str(),
                suffix.c_str());
    }

    return result;
}

/* Loads one of the game's own missions, which rpk checked when it packed them.
 */
bool Mission::LoadBuffer(const std::string& script) { return LoadScript(script, false); }

[[nodiscard]] bool Mission::LoadBinaryBuffer(const std::vector<uint8_t>& script) {
    auto decoded_script = script;

    Rpk::Decode(decoded_script.data(), decoded_script.size());

    std::string jscript(decoded_script.begin(), decoded_script.end());

    return LoadScript(jscript, true);
}

bool Mission::LoadFile(const std::filesystem::path& path) {
    std::ifstream fs(path);
    bool result{false};

    if (fs) {
        std::string contents((std::istreambuf_iterator<char>(fs)), std::istreambuf_iterator<char>());

        result = LoadScript(contents, true) && LoadTexts(path);
    }

    return result;
}

const std::vector<std::string> Mission::GetMissionHashes() const { return m_mission->hash; }

bool Mission::IdentifyMission(const std::string hash) const {
    return std::find(m_mission->hash.begin(), m_mission->hash.end(), hash) != m_mission->hash.end();
}
