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

#include "missionmanager.hpp"

#include "maxregistryhandler.hpp"
#include "resource_manager.hpp"

std::unique_ptr<MissionRegistry> MissionManager::m_missionregistry;

MissionManager::MissionManager() {
    if (!m_missionregistry) {
        m_missionregistry = std::make_unique<MissionRegistry>(ResourceManager_FilePathGamePref);
    }
}

MissionManager::~MissionManager() {}

void MissionManager::SetupMission() {
    m_mission_start = false;

    if (m_mission) {
        MaxRegistryHandler::Init();
        m_gameruleshandler = std::make_unique<GameRulesHandler>();
        m_winlosshandler = std::make_unique<WinLossHandler>();

        if (!m_gameruleshandler->LoadScript(*m_mission) || !m_winlosshandler->LoadScript(*m_mission)) {
            m_gameruleshandler.reset();
            m_winlosshandler.reset();
            m_mission.reset();
        }
    }
}

bool MissionManager::LoadMission(const MissionCategory category, const std::string hash) {
    return LoadMission(FindMission(category, hash));
}

bool MissionManager::LoadMission(const MissionCategory category, const uint32_t index) {
    const auto& missions = m_missionregistry->GetMissions(category);
    bool result;

    if (missions.size() > index) {
        result = LoadMission(missions[index]);

    } else {
        result = false;
    }

    return result;
}

/* The current mission is a copy, so a game never writes into the registry's entries. A save holds no texts, a mission
 * that came from a file gets them from its registry entry.
 */
bool MissionManager::LoadMission(std::shared_ptr<Mission> mission) {
    m_mission = mission ? std::make_shared<Mission>(*mission) : nullptr;

    if (m_mission) {
        const auto& missions = GetMissions(m_mission->GetCategory());
        bool is_done{m_mission->HasTexts()};

        for (size_t i = 0; i < missions.size() && !is_done; ++i) {
            if (missions[i]->GetId() == m_mission->GetId()) {
                m_mission->CopyTexts(*missions[i]);
                is_done = true;
            }
        }
    }

    SetupMission();

    return m_mission ? true : false;
}

const std::unique_ptr<GameRulesHandler>& MissionManager::GetGameRulesHandler() const { return m_gameruleshandler; }

const std::unique_ptr<WinLossHandler>& MissionManager::GetWinLossHandler() const { return m_winlosshandler; }

const std::shared_ptr<Mission> MissionManager::GetMission() const { return m_mission; }

const std::shared_ptr<Mission> MissionManager::FindMission(const MissionCategory category,
                                                           const std::string hash) const {
    return m_missionregistry->GetMission(category, hash);
}

void MissionManager::ResetMission() {
    m_mission.reset();
    m_mission_start = false;
    MaxRegistryHandler::Reset();
}

void MissionManager::SetMissionStart(const bool mission_start) { m_mission_start = mission_start; }

bool MissionManager::IsMissionStart() const { return m_mission_start; }

const std::vector<std::shared_ptr<Mission>>& MissionManager::GetMissions(
    const MissionCategory category) const noexcept {
    return m_missionregistry->GetMissions(category);
}

int32_t MissionManager::GetMissionIndex(const MissionCategory category, const std::vector<std::string>& hashes) const {
    const auto& missions = GetMissions(category);
    auto result = MissionManager::InvalidID;

    for (size_t i = 0; i < hashes.size() && result == MissionManager::InvalidID; ++i) {
        for (size_t index = 0; index < missions.size() && result == MissionManager::InvalidID; ++index) {
            if (missions[index]->IdentifyMission(hashes[i])) {
                result = static_cast<int32_t>(index);
            }
        }
    }

    return result;
}

int32_t MissionManager::GetMissionIndex(const MissionCategory category, const std::string hash) const {
    return GetMissionIndex(category, std::vector<std::string>{hash});
}

/* Missions match by their hashes, so a mission built from a save finds its registry entry too. */
int32_t MissionManager::GetMissionIndex(const std::shared_ptr<Mission> mission) const {
    auto result = MissionManager::InvalidID;

    if (mission) {
        result = GetMissionIndex(mission->GetCategory(), mission->GetMissionHashes());
    }

    return result;
}

void MissionManager::HandleMissionStateChanges() { MaxRegistryHandler::Update(); }
