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

#ifndef MISSION_HPP
#define MISSION_HPP

#include <variant>
#include <vector>

#include "resource_manager.hpp"
struct MissionObject;

enum MissionCategory {
    MISSION_CATEGORY_CUSTOM,
    MISSION_CATEGORY_TRAINING,
    MISSION_CATEGORY_CAMPAIGN,
    MISSION_CATEGORY_HOT_SEAT,
    MISSION_CATEGORY_MULTI,
    MISSION_CATEGORY_DEMO,
    MISSION_CATEGORY_SCENARIO,
    MISSION_CATEGORY_MULTI_PLAYER_SCENARIO,
    MISSION_CATEGORY_COUNT
};

class Mission {
    std::unique_ptr<MissionObject> m_mission;

    [[nodiscard]] bool LoadScript(const std::string& script, const bool needs_check);
    [[nodiscard]] bool LoadTexts(const std::filesystem::path& path);
    [[nodiscard]] std::string GetText(const std::string& item) const;

public:
    using ResourceType = std::variant<std::vector<ResourceID>, std::vector<std::filesystem::path>>;

    struct Story {
        std::string text;

        ResourceType background;
        ResourceType video;
        ResourceType music;
    };

    Mission();
    Mission(const Mission& other);
    ~Mission();

    [[nodiscard]] bool LoadFile(const std::filesystem::path& path);
    [[nodiscard]] bool LoadBuffer(const std::string& script);
    [[nodiscard]] bool LoadBinaryBuffer(const std::vector<uint8_t>& script);

    /* Only missions from files bring their texts along, those of the game are in the text resource. */
    [[nodiscard]] bool HasTexts() const;
    void CopyTexts(const Mission& other);

    [[nodiscard]] std::string GetId() const;
    [[nodiscard]] std::string GetTitle() const;
    [[nodiscard]] MissionCategory GetCategory() const;
    [[nodiscard]] std::string GetDescription() const;
    [[nodiscard]] const std::vector<std::string> GetMissionHashes() const;
    [[nodiscard]] std::filesystem::path GetMission() const;
    bool SetMission(std::filesystem::path path);
    [[nodiscard]] std::string GetScript() const;
    [[nodiscard]] std::unique_ptr<std::vector<uint8_t>> GetBinaryScript() const;

    [[nodiscard]] bool IdentifyMission(const std::string hash) const;

    [[nodiscard]] bool HasIntroInfo() const;
    [[nodiscard]] bool GetIntroInfo(Story& story) const;

    [[nodiscard]] bool HasVictoryInfo() const;
    [[nodiscard]] bool GetVictoryInfo(Story& story) const;

    [[nodiscard]] bool HasDefeatInfo() const;
    [[nodiscard]] bool GetDefeatInfo(Story& story) const;

    [[nodiscard]] bool HasWinLossConditions() const;
    [[nodiscard]] ResourceID GetWinLossConditions() const;

    [[nodiscard]] bool HasGameRules() const;
    [[nodiscard]] ResourceID GetGameRules() const;

    [[nodiscard]] static std::string Mission_Sha256(const std::filesystem::path& path);
};

#endif /* MISSION_HPP */
