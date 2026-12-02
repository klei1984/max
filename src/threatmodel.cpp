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

#include "threatmodel.hpp"

#include <algorithm>
#include <cstdlib>

#include "access.hpp"
#include "game_manager.hpp"
#include "resource_manager.hpp"
#include "units_manager.hpp"
#include "world.hpp"

static const ResourceID ThreatModel_ClassTypes[ThreatModel::CLASS_COUNT] = {TANK, CLNTRANS, FIGHTER, SUBMARNE};

static uint32_t ThreatModel_Tick;

// visible enemies may have moved, fired or been hit since the last tick
void ThreatModel_BeginTick() { ++ThreatModel_Tick; }

// the half height of a disc's column, as the threat maps count a disc's cells
static int32_t ThreatModel_GetHalfHeight(int32_t radius, int32_t distance_x) {
    int32_t result = radius;

    while (result * result + distance_x * distance_x > radius * radius) {
        --result;
    }

    return result;
}

ThreatModel::ThreatModel() {}

ThreatModel::~ThreatModel() {}

void ThreatModel::Reset() {
    width = 0;
    height = 0;
    is_built = false;
    water_cells.clear();
    sources.clear();
    visible_records.clear();

    for (auto& bucket : buckets) {
        bucket.attack = 0;
        bucket.users = 0;
        bucket.shots.clear();
        bucket.shots.shrink_to_fit();
    }

    for (auto& plane : sight_planes) {
        plane.clear();
        plane.shrink_to_fit();
    }

    for (auto& plane : detection_planes) {
        plane.clear();
        plane.shrink_to_fit();
    }

    for (auto& plane : support_planes) {
        plane.clear();
        plane.shrink_to_fit();
    }

    supporters.clear();
    is_support_built = false;

    disabled_plane.clear();
    disabled_plane.shrink_to_fit();

    for (auto& changes : fire_changes) {
        changes.clear();
    }

    for (auto& changes : detection_changes) {
        changes.clear();
    }

    support_changes.clear();
    disabled_changes.clear();
    belief_changes.clear();
    views.clear();
    view_order = 0;

    sight_changes.fill(Bounds());
}

/* The map's size, the water and coast cells, the only ones submarines and corvettes fire at, and the open water cells,
 * where a sea transport is stealthy.
 */
void ThreatModel::Allocate() {
    auto world = ResourceManager_GetActiveWorld();

    width = ResourceManager_MapSize.x;
    height = ResourceManager_MapSize.y;

    water_cells.assign(width * height, 0);

    for (int32_t grid_x = 0; grid_x < width; ++grid_x) {
        for (int32_t grid_y = 0; grid_y < height; ++grid_y) {
            const int32_t surface_type = world->GetSurfaceType(grid_x, grid_y);

            if (surface_type & (SURFACE_TYPE_WATER | SURFACE_TYPE_COAST)) {
                water_cells[grid_x * height + grid_y] |= WATER_OR_COAST;
            }

            if (surface_type == SURFACE_TYPE_WATER) {
                water_cells[grid_x * height + grid_y] |= OPEN_WATER;
            }
        }
    }

    for (auto& plane : support_planes) {
        plane.assign(width * height, 0);
    }

    disabled_plane.assign(width * height, 0);

    for (auto& changes : fire_changes) {
        changes.assign(width, 0);
    }

    for (auto& changes : detection_changes) {
        changes.assign(width, 0);
    }

    support_changes.assign(width, 0);
    disabled_changes.assign(width, 0);
    belief_changes.assign(width, 0);
}

bool ThreatModel::IsBuilt() const { return is_built; }

uint16_t ThreatModel::GetRiskLevel(ResourceID unit_type) {
    uint16_t result;

    switch (unit_type) {
        case CLNTRANS: {
            result = 7;
        } break;

        case SUBMARNE: {
            result = 6;
        } break;

        case COMMANDO: {
            result = 5;
        } break;

        case SURVEYOR: {
            result = 2;
        } break;

        default: {
            if (ResourceManager_GetUnit(unit_type).GetFlags() & MOBILE_AIR_UNIT) {
                result = 3;

            } else {
                result = 1;
            }
        } break;
    }

    return result;
}

uint16_t ThreatModel::GetRiskLevel(UnitInfo* unit) {
    uint16_t result;
    int32_t team_index;

    result = GetRiskLevel(unit->GetUnitType());

    if (result >= 4) {
        for (team_index = PLAYER_TEAM_RED; team_index < PLAYER_TEAM_MAX - 1; ++team_index) {
            if (unit->team != team_index && unit->IsDetectedByTeam(team_index)) {
                break;
            }
        }

        if (team_index < PLAYER_TEAM_MAX - 1) {
            result = 1;

        } else if (result == 5 && unit->shots == 0) {
            result = 4;
        }
    }

    return result;
}

/* Every record is checked when the records changed or a new turn began, otherwise those in sight once per tick. The
 * team's own armed units are checked once per tick.
 */
void ThreatModel::Update(const SmartList<SpottedUnit>& records, uint32_t epoch,
                         const SmartList<UnitInfo>& ground_forces, const SmartList<UnitInfo>& air_force) {
    if (width != ResourceManager_MapSize.x || height != ResourceManager_MapSize.y) {
        Reset();
        Allocate();
    }

    ++change_sequence;

    if (!is_support_built || support_tick != ThreatModel_Tick) {
        ReconcileSupport(ground_forces, air_force);

        is_support_built = true;
        support_tick = ThreatModel_Tick;
    }

    sight_changes.fill(Bounds());

    if (!is_built || built_epoch != epoch || built_turn != GameManager_TurnCounter) {
        Reconcile(records);

        is_built = true;
        built_epoch = epoch;
        built_turn = GameManager_TurnCounter;
        built_tick = ThreatModel_Tick;

    } else if (built_tick != ThreatModel_Tick) {
        RefreshVisible(records);

        built_tick = ThreatModel_Tick;
    }
}

// sight first, since the fire of a clipped source follows its team's sight
void ThreatModel::Reconcile(const SmartList<SpottedUnit>& records) {
    ++pass;

    visible_records.clear();

    for (auto it = records.Begin(), it_end = records.End(); it != it_end; ++it) {
        SpottedUnit* const record = it->Get();
        auto [entry, is_new] = sources.try_emplace(record);
        Source& source = entry->second;

        if (is_new) {
            source.record = record;
        }

        source.pass = pass;

        UpdateSight(source, MakeSightKey(*record));
        UpdateDisabled(source, MakeDisabledKey(*record));

        if (record->IsVisible()) {
            visible_records.push_back(record);
        }
    }

    for (auto it = sources.begin(); it != sources.end();) {
        if (it->second.pass != pass) {
            Unstamp(it->second);
            UpdateSight(it->second, SightKey());
            UpdateDisabled(it->second, DisabledKey());

            it = sources.erase(it);

        } else {
            ++it;
        }
    }

    for (auto it = records.Begin(), it_end = records.End(); it != it_end; ++it) {
        Source& source = sources.find(it->Get())->second;
        const SourceKey key = MakeKey(*it->Get(), source.sight_key);

        UpdateFire(source, key);
    }
}

// a record in sight changes its sight and fire; a changed sight also reaches the clipped sources of its team
void ThreatModel::RefreshVisible(const SmartList<SpottedUnit>& records) {
    for (SpottedUnit* const record : visible_records) {
        auto entry = sources.find(record);

        if (entry != sources.end()) {
            UpdateSight(entry->second, MakeSightKey(*record));
            UpdateDisabled(entry->second, MakeDisabledKey(*record));
        }
    }

    if (IsSightChanged()) {
        for (auto it = records.Begin(), it_end = records.End(); it != it_end; ++it) {
            SpottedUnit* const record = it->Get();
            auto entry = sources.find(record);

            if (entry != sources.end()) {
                Source& source = entry->second;
                const SourceKey key = record->IsVisible() ? MakeKey(*record, source.sight_key) : source.key;

                UpdateFire(source, key);
            }
        }

    } else {
        for (SpottedUnit* const record : visible_records) {
            auto entry = sources.find(record);

            if (entry != sources.end()) {
                const SourceKey key = MakeKey(*record, entry->second.sight_key);

                UpdateFire(entry->second, key);
            }
        }
    }
}

/* Own armed units are stamped again when their cell, shots or order changed, and taken out when they left the forces.
 */
void ThreatModel::ReconcileSupport(const SmartList<UnitInfo>& ground_forces, const SmartList<UnitInfo>& air_force) {
    ++support_pass;

    UpdateSupporters(ground_forces, SUPPORT_GROUND);
    UpdateSupporters(air_force, SUPPORT_AIR);

    for (auto it = supporters.begin(); it != supporters.end();) {
        if (it->second.pass != support_pass) {
            StampSupport(it->second.key, -1);

            it = supporters.erase(it);

        } else {
            ++it;
        }
    }
}

void ThreatModel::UpdateSupporters(const SmartList<UnitInfo>& units, uint8_t support) {
    for (auto it = units.Begin(), it_end = units.End(); it != it_end; ++it) {
        const SupportKey key = MakeSupportKey(*it, support);
        Supporter& supporter = supporters[it->Get()];

        supporter.pass = support_pass;

        if (!(key == supporter.key)) {
            StampSupport(supporter.key, -1);

            supporter.key = key;

            StampSupport(key, 1);
        }
    }
}

/* An own unit supports while it has shots and is neither idle nor disabled: attack times shots over its range, three
 * cells less without move and fire, as the threat maps subtract it.
 */
ThreatModel::SupportKey ThreatModel::MakeSupportKey(const UnitInfo& unit, uint8_t support) {
    SupportKey key;

    if (unit.shots > 0 && unit.GetOrder() != ORDER_IDLE && unit.GetOrder() != ORDER_DISABLE) {
        UnitValues* const values = unit.GetBaseValues();
        int32_t radius = values->GetAttribute(ATTRIB_RANGE);

        if (!values->GetAttribute(ATTRIB_MOVE_AND_FIRE)) {
            radius -= 3;
        }

        if (radius > 0) {
            key.is_support = true;
            key.support = support;
            key.position = Point(unit.grid_x, unit.grid_y);
            key.radius = radius;
            key.value = values->GetAttribute(ATTRIB_ATTACK) * unit.shots;
        }
    }

    return key;
}

void ThreatModel::StampSupport(const SupportKey& key, int32_t weight) {
    if (key.is_support) {
        std::vector<int32_t>& plane = support_planes[key.support];
        const int32_t first_x = std::max(key.position.x - key.radius, 0);
        const int32_t last_x = std::min(key.position.x + key.radius, width - 1);
        const int32_t value = weight * key.value;

        for (int32_t grid_x = first_x; grid_x <= last_x; ++grid_x) {
            const int32_t half_height = ThreatModel_GetHalfHeight(key.radius, grid_x - key.position.x);
            const int32_t first_y = std::max(key.position.y - half_height, 0);
            const int32_t last_y = std::min(key.position.y + half_height, height - 1);
            int32_t* const column = &plane[grid_x * height];

            for (int32_t grid_y = first_y; grid_y <= last_y; ++grid_y) {
                column[grid_y] += value;
            }
        }

        MarkColumns(support_changes, first_x, last_x);
    }
}

void ThreatModel::UpdateSight(Source& source, const SightKey& key) {
    if (!(key == source.sight_key)) {
        StampSight(source.sight_key, -1);

        source.sight_key = key;

        StampSight(key, 1);
    }
}

void ThreatModel::UpdateDisabled(Source& source, const DisabledKey& key) {
    if (!(key == source.disabled_key)) {
        StampDisabled(source.disabled_key, -1);

        source.disabled_key = key;

        StampDisabled(key, 1);
    }
}

/* A record the team knows disabled, near which a commando without shots counts as seen, as the threat maps had it.
 */
ThreatModel::DisabledKey ThreatModel::MakeDisabledKey(const SpottedUnit& record) {
    DisabledKey key;

    if (record.IsDisabled()) {
        key.is_disabled = true;
        key.position = record.GetLastPosition();
    }

    return key;
}

void ThreatModel::StampDisabled(const DisabledKey& key, int32_t weight) {
    if (key.is_disabled) {
        AddSightDisc(disabled_plane, key.position, DISABLED_RADIUS, weight);
        MarkColumns(disabled_changes, key.position.x - DISABLED_RADIUS, key.position.x + DISABLED_RADIUS);
    }
}

/* The columns of a view input that changed in this update.
 */
void ThreatModel::MarkColumns(std::vector<uint32_t>& changes, int32_t first_x, int32_t last_x) {
    first_x = std::max(first_x, 0);
    last_x = std::min(last_x, width - 1);

    for (int32_t grid_x = first_x; grid_x <= last_x; ++grid_x) {
        changes[grid_x] = change_sequence;
    }
}

void ThreatModel::UpdateFire(Source& source, const SourceKey& key) {
    if (!(key == source.key) || (key.is_clipped && IsSightChanged(key))) {
        Restamp(source, key);
    }
}

// a record counts for its team's sight while the team knows it active, as the heat maps count a unit's scan
ThreatModel::SightKey ThreatModel::MakeSightKey(const SpottedUnit& record) {
    SightKey key;
    UnitValues* const values = record.GetValues();
    const uint16_t team = record.GetUnitTeam();

    if (values && team < PLAYER_TEAM_MAX && UnitsManager_TeamInfo[team].team_type != TEAM_TYPE_NONE &&
        (record.GetUnitFlags() & SELECTABLE) && record.GetHits() > 0 && !record.IsIdle() && !record.IsDisabled()) {
        const ResourceID unit_type = record.GetUnitType();

        key.is_sight = true;
        key.is_stealth_land_detector = Access_IsStealthLandDetector(unit_type);
        key.is_stealth_sea_detector = Access_IsStealthSeaDetector(unit_type);
        key.team = team;
        key.position = record.GetLastPosition();
        key.scan = values->GetAttribute(ATTRIB_SCAN) + record.GetAreaRadius();
        key.next_turn_scan = key.scan + values->GetAttribute(ATTRIB_SPEED);
    }

    return key;
}

// the record's scan now and after a turn's move, on its team's sight and on the detection planes it adds to
void ThreatModel::StampSight(const SightKey& key, int32_t weight) {
    if (key.is_sight) {
        Bounds& bounds = sight_changes[key.team];

        for (int32_t horizon = 0; horizon < HORIZON_COUNT; ++horizon) {
            const int32_t radius = horizon == HORIZON_NOW ? key.scan : key.next_turn_scan;

            AddSightDisc(GetSightPlane(key.team, horizon), key.position, radius, weight);

            if (key.is_stealth_land_detector) {
                AddSightDisc(GetDetectionPlane(DETECTION_STEALTH_LAND, horizon), key.position, radius, weight);
            }

            if (key.is_stealth_sea_detector) {
                AddSightDisc(GetDetectionPlane(DETECTION_STEALTH_SEA, horizon), key.position, radius, weight);
            }
        }

        if (key.is_stealth_land_detector) {
            MarkColumns(detection_changes[DETECTION_STEALTH_LAND], key.position.x - key.next_turn_scan,
                        key.position.x + key.next_turn_scan);
        }

        if (key.is_stealth_sea_detector) {
            MarkColumns(detection_changes[DETECTION_STEALTH_SEA], key.position.x - key.next_turn_scan,
                        key.position.x + key.next_turn_scan);
        }

        bounds.first_x = std::min(bounds.first_x, key.position.x - key.next_turn_scan);
        bounds.first_y = std::min(bounds.first_y, key.position.y - key.next_turn_scan);
        bounds.last_x = std::max(bounds.last_x, key.position.x + key.next_turn_scan);
        bounds.last_y = std::max(bounds.last_y, key.position.y + key.next_turn_scan);
    }
}

void ThreatModel::AddSightDisc(std::vector<int16_t>& plane, Point center, int32_t radius, int32_t weight) {
    const int32_t first_x = std::max(center.x - radius, 0);
    const int32_t last_x = std::min(center.x + radius, width - 1);

    for (int32_t grid_x = first_x; grid_x <= last_x; ++grid_x) {
        const int32_t half_height = ThreatModel_GetHalfHeight(radius, grid_x - center.x);
        const int32_t first_y = std::max(center.y - half_height, 0);
        const int32_t last_y = std::min(center.y + half_height, height - 1);
        int16_t* const column = &plane[grid_x * height];

        for (int32_t grid_y = first_y; grid_y <= last_y; ++grid_y) {
            column[grid_y] += weight;
        }
    }
}

std::vector<int16_t>& ThreatModel::GetSightPlane(int32_t team, int32_t horizon) {
    std::vector<int16_t>& plane = sight_planes[team * HORIZON_COUNT + horizon];

    if (plane.empty()) {
        plane.assign(width * height, 0);
    }

    return plane;
}

std::vector<int16_t>& ThreatModel::GetDetectionPlane(int32_t detection, int32_t horizon) {
    std::vector<int16_t>& plane = detection_planes[detection * HORIZON_COUNT + horizon];

    if (plane.empty()) {
        plane.assign(width * height, 0);
    }

    return plane;
}

bool ThreatModel::IsSightChanged() const {
    bool result = false;

    for (const Bounds& bounds : sight_changes) {
        if (bounds.first_x <= bounds.last_x) {
            result = true;
            break;
        }
    }

    return result;
}

// the sight of the source's team changed within the source's footprint in this update
bool ThreatModel::IsSightChanged(const SourceKey& key) const {
    const Bounds& bounds = sight_changes[key.team];
    const int32_t radius = key.range + key.widening + key.blast_radius + key.speed;

    return bounds.first_x <= key.position.x + radius && bounds.last_x >= key.position.x - radius &&
           bounds.first_y <= key.position.y + radius && bounds.last_y >= key.position.y - radius;
}

// a stealthy unit on the cell is thought detected by an enemy at the horizon
bool ThreatModel::IsDetected(int32_t gate, int32_t horizon, int32_t index) const {
    bool result;

    if (gate == GATE_NONE) {
        result = true;

    } else {
        const int32_t detection = gate == GATE_STEALTH_LAND ? DETECTION_STEALTH_LAND : DETECTION_STEALTH_SEA;
        const std::vector<int16_t>& plane = detection_planes[detection * HORIZON_COUNT + horizon];

        result = !plane.empty() && plane[index] > 0;
    }

    return result;
}

void ThreatModel::Restamp(Source& source, const SourceKey& key) {
    Unstamp(source);

    source.key = key;

    if (key.is_source) {
        Stamp(source);

    } else if (key.is_mine) {
        StampMine(source);
    }
}

// a record is a source when the team knows it armed and able to fire, by the rules of the threat maps; a source that
// reaches beyond its own scan is clipped to its team's sight
ThreatModel::SourceKey ThreatModel::MakeKey(const SpottedUnit& record, const SightKey& sight_key) {
    SourceKey key;
    const ResourceID unit_type = record.GetUnitType();
    UnitValues* const values = record.GetValues();

    if (values && (unit_type == LANDMINE || unit_type == SEAMINE)) {
        key.is_mine = true;
        key.unit_type = unit_type;
        key.team = record.GetUnitTeam();
        key.position = record.GetLastPosition();
        key.attack = values->GetAttribute(ATTRIB_ATTACK);

    } else if (values && values->GetAttribute(ATTRIB_ATTACK) > 0 && values->GetAttribute(ATTRIB_ROUNDS) > 0 &&
               record.GetAmmo() > 0 && record.GetHits() > 0 && !record.IsIdle() && !record.IsDisabled() &&
               unit_type != LANDMINE && unit_type != SEAMINE &&
               ((unit_type != COMMANDO && unit_type != SUBMARNE) || record.IsVisible())) {
        key.is_source = true;
        key.is_air = (record.GetUnitFlags() & MOBILE_AIR_UNIT) != 0;
        key.is_move_and_fire = values->GetAttribute(ATTRIB_MOVE_AND_FIRE) != 0;
        key.unit_type = unit_type;
        key.team = record.GetUnitTeam();
        key.position = record.GetLastPosition();
        key.widening = record.GetAreaRadius();
        key.attack = values->GetAttribute(ATTRIB_ATTACK);
        key.range = values->GetAttribute(ATTRIB_RANGE);
        key.blast_radius = values->GetAttribute(ATTRIB_ATTACK_RADIUS);
        key.rounds = values->GetAttribute(ATTRIB_ROUNDS);
        key.speed = values->GetAttribute(ATTRIB_SPEED);
        key.shots = record.GetShots();
        key.ammo = record.GetAmmo();
        key.is_clipped = !sight_key.is_sight || key.range + key.blast_radius > values->GetAttribute(ATTRIB_SCAN);
    }

    return key;
}

// shots a source has left next turn after moving the given cells, as the AI counts them for its own units
static int32_t ThreatModel_GetShotsAfterMove(bool is_move_and_fire, int32_t rounds, int32_t speed, int32_t turn_shots,
                                             int32_t moved) {
    int32_t result;

    if (moved > speed) {
        result = 0;

    } else if (is_move_and_fire) {
        result = turn_shots;

    } else {
        result = std::min(turn_shots, ((speed - moved) * rounds) / speed);
    }

    return result;
}

/* A known mine hits on its own cell, and counts for every class but aircraft, as the threat maps counted it.
 */
void ThreatModel::StampMine(Source& source) {
    for (int32_t target_class = 0; target_class < CLASS_COUNT; ++target_class) {
        if (target_class != CLASS_AIR) {
            AddDisc(source, target_class, GROUP_MINE, std::max(source.key.attack, 1), 0, 1, false, nullptr);
        }
    }
}

// the source's reaction fire, next turn's direct fire and next turn's fire after an approach, for each class it can hit;
// fire at aircraft is not clipped, as their threat maps keep every known threat
void ThreatModel::Stamp(Source& source) {
    const SourceKey& key = source.key;
    const bool is_water_only = key.unit_type == SUBMARNE || key.unit_type == CORVETTE;
    const int32_t range = key.range + key.widening;
    const int32_t reach = range + key.blast_radius;
    const int32_t reaction_shots = std::min(key.shots, key.ammo);
    const int32_t turn_shots = std::min(key.rounds, std::max(0, key.ammo - reaction_shots));
    const int32_t approach_group = key.is_air ? GROUP_APPROACH_AIR : GROUP_APPROACH_GROUND;
    const int16_t* now_sight = nullptr;
    const int16_t* next_turn_sight = nullptr;

    if (key.is_clipped) {
        now_sight = GetSightPlane(key.team, HORIZON_NOW).data();
        next_turn_sight = GetSightPlane(key.team, HORIZON_NEXT_TURN).data();
    }

    for (int32_t target_class = 0; target_class < CLASS_COUNT; ++target_class) {
        if (Access_IsValidAttackTargetType(key.unit_type, ThreatModel_ClassTypes[target_class])) {
            const int16_t* const reaction_sight = target_class == CLASS_AIR ? nullptr : now_sight;
            const int16_t* const turn_sight = target_class == CLASS_AIR ? nullptr : next_turn_sight;
            int32_t attack = key.attack;

            if (target_class == CLASS_SUBMARINE && (key.unit_type == BOMBER || key.unit_type == ALNPLANE)) {
                attack /= 2;
            }

            attack = std::max(attack, 1);

            AddDisc(source, target_class, GROUP_REACTION, attack, range, reaction_shots, is_water_only, reaction_sight);
            AddDisc(source, target_class, GROUP_DIRECT, attack, reach, turn_shots, is_water_only, turn_sight);

            if (turn_shots > 0 && key.speed > 0) {
                const int32_t first_shots =
                    ThreatModel_GetShotsAfterMove(key.is_move_and_fire, key.rounds, key.speed, turn_shots, 1);

                for (int32_t moved = 1; moved <= key.speed; ++moved) {
                    const int32_t shots =
                        ThreatModel_GetShotsAfterMove(key.is_move_and_fire, key.rounds, key.speed, turn_shots, moved);
                    const int32_t next_shots = ThreatModel_GetShotsAfterMove(key.is_move_and_fire, key.rounds,
                                                                             key.speed, turn_shots, moved + 1);

                    AddDisc(source, target_class, approach_group, attack, reach + moved, shots - next_shots,
                            is_water_only, turn_sight);
                }

                AddDisc(source, target_class, approach_group, attack, reach, -first_shots, is_water_only, turn_sight);
            }
        }
    }
}

void ThreatModel::Unstamp(Source& source) {
    for (const Run& run : source.runs) {
        Bucket& bucket = buckets[run.bucket];
        int16_t* const column = &bucket.shots[run.grid_x * height];

        for (int32_t grid_y = run.grid_y_first; grid_y <= run.grid_y_last; ++grid_y) {
            column[grid_y] -= run.weight;
        }

        fire_changes[run.bucket / CLASS_BUCKET_COUNT][run.grid_x] = change_sequence;

        if (--bucket.users == 0) {
            bucket.attack = 0;
        }
    }

    source.runs.clear();
}

// the cells within the radius, as the threat maps count them, limited to water or to the given sight when asked
void ThreatModel::AddDisc(Source& source, int32_t target_class, int32_t group, int32_t attack, int32_t radius,
                          int32_t weight, bool is_water_only, const int16_t* sight) {
    if (weight != 0 && radius >= 0) {
        const uint16_t bucket = FindBucket(target_class, group, attack);
        const Point center = source.key.position;
        const int32_t first_x = std::max(center.x - radius, 0);
        const int32_t last_x = std::min(center.x + radius, width - 1);

        for (int32_t grid_x = first_x; grid_x <= last_x; ++grid_x) {
            const int32_t half_height = ThreatModel_GetHalfHeight(radius, grid_x - center.x);
            const int32_t first_y = std::max(center.y - half_height, 0);
            const int32_t last_y = std::min(center.y + half_height, height - 1);

            if (is_water_only || sight) {
                const int32_t column = grid_x * height;
                int32_t run_y = -1;

                for (int32_t grid_y = first_y; grid_y <= last_y + 1; ++grid_y) {
                    const bool is_covered = grid_y <= last_y &&
                                            (!is_water_only || (water_cells[column + grid_y] & WATER_OR_COAST)) &&
                                            (!sight || sight[column + grid_y] > 0);

                    if (is_covered && run_y < 0) {
                        run_y = grid_y;

                    } else if (!is_covered && run_y >= 0) {
                        AddRun(source, bucket, grid_x, run_y, grid_y - 1, weight);

                        run_y = -1;
                    }
                }

            } else if (first_y <= last_y) {
                AddRun(source, bucket, grid_x, first_y, last_y, weight);
            }
        }

        if (buckets[bucket].users == 0) {
            buckets[bucket].attack = 0;
        }
    }
}

void ThreatModel::AddRun(Source& source, uint16_t bucket, int32_t grid_x, int32_t grid_y_first, int32_t grid_y_last,
                         int32_t weight) {
    int16_t* const column = &buckets[bucket].shots[grid_x * height];

    for (int32_t grid_y = grid_y_first; grid_y <= grid_y_last; ++grid_y) {
        column[grid_y] += weight;
    }

    fire_changes[bucket / CLASS_BUCKET_COUNT][grid_x] = change_sequence;

    ++buckets[bucket].users;

    source.runs.push_back({bucket, static_cast<int16_t>(grid_x), static_cast<int16_t>(grid_y_first),
                           static_cast<int16_t>(grid_y_last), static_cast<int16_t>(weight)});
}

// the bucket of an attack value; beyond the limit the two closest values share the bucket of the larger one
uint16_t ThreatModel::FindBucket(int32_t target_class, int32_t group, int32_t attack) {
    const int32_t first = (target_class * GROUP_COUNT + group) * BUCKET_LIMIT;
    int32_t free_slot = -1;

    for (int32_t slot = first; slot < first + BUCKET_LIMIT; ++slot) {
        if (buckets[slot].attack == attack) {
            return slot;
        }

        if (buckets[slot].attack == 0 && free_slot < 0) {
            free_slot = slot;
        }
    }

    if (free_slot < 0) {
        int32_t lower = -1;
        int32_t upper = -1;
        int32_t smallest_gap = INT32_MAX;
        bool is_new_lower = false;
        bool is_new_upper = false;

        for (int32_t slot = first; slot < first + BUCKET_LIMIT; ++slot) {
            const int32_t value = buckets[slot].attack;

            for (int32_t other = slot + 1; other < first + BUCKET_LIMIT; ++other) {
                const int32_t gap = std::abs(buckets[other].attack - value);

                if (gap < smallest_gap) {
                    smallest_gap = gap;
                    lower = value < buckets[other].attack ? slot : other;
                    upper = value < buckets[other].attack ? other : slot;
                    is_new_lower = false;
                    is_new_upper = false;
                }
            }

            const int32_t gap = std::abs(attack - value);

            if (gap < smallest_gap) {
                smallest_gap = gap;
                lower = slot;
                upper = slot;
                is_new_lower = attack < value;
                is_new_upper = attack > value;
            }
        }

        if (is_new_lower) {
            return upper;
        }

        if (is_new_upper) {
            buckets[upper].attack = attack;

            MarkColumns(fire_changes[target_class], 0, width - 1);

            return upper;
        }

        MergeBucket(lower, upper);

        free_slot = lower;
    }

    if (buckets[free_slot].shots.empty()) {
        buckets[free_slot].shots.assign(width * height, 0);
    }

    buckets[free_slot].attack = attack;

    return free_slot;
}

void ThreatModel::MergeBucket(uint16_t from, uint16_t to) {
    Bucket& source_bucket = buckets[from];
    Bucket& target_bucket = buckets[to];

    for (size_t index = 0; index < source_bucket.shots.size(); ++index) {
        target_bucket.shots[index] += source_bucket.shots[index];
        source_bucket.shots[index] = 0;
    }

    target_bucket.users += source_bucket.users;
    source_bucket.users = 0;
    source_bucket.attack = 0;

    MarkColumns(fire_changes[from / CLASS_BUCKET_COUNT], 0, width - 1);

    for (auto& entry : sources) {
        for (Run& run : entry.second.runs) {
            if (run.bucket == from) {
                run.bucket = to;
            }
        }
    }
}

/* The buckets of the class that hold shots, with the damage of one shot at the armor.
 */
void ThreatModel::MakeTerms(ClassTerms& terms, int32_t target_class, int32_t armor) const {
    for (int32_t group = 0; group < GROUP_COUNT; ++group) {
        GroupTerms& group_terms = terms.groups[group];
        const int32_t first = target_class * CLASS_BUCKET_COUNT + group * BUCKET_LIMIT;

        group_terms.count = 0;

        for (int32_t slot = first; slot < first + BUCKET_LIMIT; ++slot) {
            const Bucket& bucket = buckets[slot];

            if (bucket.attack > 0) {
                group_terms.terms[group_terms.count] = Term{bucket.shots.data(), std::max(1, bucket.attack - armor)};
                ++group_terms.count;
            }
        }
    }
}

int32_t ThreatModel::SumTerms(const GroupTerms& group, int32_t index) {
    int32_t result = 0;

    for (int32_t term = 0; term < group.count; ++term) {
        result += group.terms[term].shots[index] * group.terms[term].damage;
    }

    return result;
}

/* The damage on the cell for a unit of the risk level and armor at the caution level: the known mines on it, reaction
 * fire, and from avoid next turn's fire on the direct fire and the approach that own support does not offset. Fire at a
 * stealthy unit counts only where an enemy is thought to detect it. Points and views both read it, so they agree.
 */
int32_t ThreatModel::GetCellDamage(const ClassTerms& terms, int32_t risk_level, int32_t armor, int32_t caution_level,
                                   int32_t grid_x, int32_t grid_y, const int8_t* const* mine_map) const {
    const int32_t index = grid_x * height + grid_y;
    const int32_t gate = GetGate(risk_level, index);
    int32_t result = SumTerms(terms.groups[GROUP_MINE], index);

    if (caution_level >= CAUTION_LEVEL_AVOID_REACTION_FIRE && IsDetected(gate, HORIZON_NOW, index)) {
        result += SumTerms(terms.groups[GROUP_REACTION], index);
    }

    if (caution_level > CAUTION_LEVEL_AVOID_REACTION_FIRE && IsDetected(gate, HORIZON_NEXT_TURN, index)) {
        result += SumTerms(terms.groups[GROUP_DIRECT], index);
        result += std::max(0, SumTerms(terms.groups[GROUP_APPROACH_GROUND], index) -
                                  support_planes[SUPPORT_GROUND][index]);
        result += std::max(0, SumTerms(terms.groups[GROUP_APPROACH_AIR], index) - support_planes[SUPPORT_AIR][index]);
    }

    if (mine_map && IsMineBeliefRead(risk_level) && mine_map[grid_x][grid_y] > 0) {
        result += std::max(1, mine_map[grid_x][grid_y] - armor);
    }

    return std::min(result, static_cast<int32_t>(INT16_MAX));
}

/* The detection a stealthy unit of the risk level needs on the cell before enemy fire counts there. A commando without
 * shots counts as seen near a record the team knows disabled, and a sea transport is stealthy only on open water.
 */
int32_t ThreatModel::GetGate(int32_t risk_level, int32_t index) const {
    int32_t result;

    switch (risk_level) {
        case 4: {
            result = disabled_plane[index] > 0 ? GATE_NONE : GATE_STEALTH_LAND;
        } break;

        case 5: {
            result = GATE_STEALTH_LAND;
        } break;

        case 6: {
            result = GATE_STEALTH_SEA;
        } break;

        case 7: {
            result = (water_cells[index] & OPEN_WATER) ? GATE_STEALTH_SEA : GATE_NONE;
        } break;

        default: {
            result = GATE_NONE;
        } break;
    }

    return result;
}

/* Surveyors find suspected mines and aircraft fly over them, so neither reads the mine belief.
 */
bool ThreatModel::IsMineBeliefRead(int32_t risk_level) { return risk_level != 2 && risk_level != 3; }

/* The damage a unit of the risk level and armor can take on the site at the caution level.
 */
int32_t ThreatModel::GetDamage(Point site, int32_t risk_level, int32_t armor, int32_t caution_level,
                               const int8_t* const* mine_map) const {
    int32_t result = 0;

    if (is_built && site.x >= 0 && site.x < width && site.y >= 0 && site.y < height) {
        ClassTerms terms;

        MakeTerms(terms, GetTargetClass(risk_level), armor);

        result = GetCellDamage(terms, risk_level, armor, caution_level, site.x, site.y, mine_map);
    }

    return result;
}

/* The damage map of the risk level, armor and caution level, as columns, brought up to date. A later request in another
 * tick may give its memory to another key.
 */
int16_t** ThreatModel::GetView(int32_t risk_level, int32_t armor, int32_t caution_level,
                               const int8_t* const* mine_map) {
    View* view = FindView(risk_level, armor, caution_level);

    if (!view) {
        view = AddView(risk_level, armor, caution_level);
    }

    view->used_tick = ThreatModel_Tick;
    view->used_order = ++view_order;

    RefreshView(*view, mine_map);

#if !defined(NDEBUG)
    CheckView(*view, mine_map);
#endif

    return view->columns.data();
}

/* A view's damage on the site as it was last brought up to date, -1 without such a view.
 */
int32_t ThreatModel::GetViewDamage(Point site, int32_t risk_level, int32_t armor, int32_t caution_level) const {
    const View* const view = FindView(risk_level, armor, caution_level);
    int32_t result = -1;

    if (view && view->is_complete && site.x >= 0 && site.x < width && site.y >= 0 && site.y < height) {
        result = view->columns[site.x][site.y];
    }

    return result;
}

/* Whether an enemy is thought to see a unit of the risk level on the site now: a stealthy unit where an enemy is thought
 * to detect it, any other unit where the sight of an enemy team is thought to reach.
 */
bool ThreatModel::IsSeen(Point site, int32_t risk_level) const {
    bool result = false;

    if (is_built && site.x >= 0 && site.x < width && site.y >= 0 && site.y < height) {
        const int32_t index = site.x * height + site.y;
        const int32_t gate = GetGate(risk_level, index);

        if (gate != GATE_NONE) {
            result = IsDetected(gate, HORIZON_NOW, index);

        } else {
            for (int32_t team = 0; team < PLAYER_TEAM_MAX && !result; ++team) {
                const std::vector<int16_t>& plane = sight_planes[team * HORIZON_COUNT + HORIZON_NOW];

                result = !plane.empty() && plane[index] > 0;
            }
        }
    }

    return result;
}

/* A suspected mine of the column changed, so the views that read the mine belief compute the column again.
 */
void ThreatModel::ChangeMineBelief(int32_t grid_x) {
    if (grid_x >= 0 && grid_x < width) {
        ++change_sequence;

        belief_changes[grid_x] = change_sequence;
    }
}

ThreatModel::View* ThreatModel::FindView(int32_t risk_level, int32_t armor, int32_t caution_level) const {
    View* result = nullptr;

    for (const auto& view : views) {
        if (view->risk_level == risk_level && view->armor == armor && view->caution_level == caution_level) {
            result = view.get();
            break;
        }
    }

    return result;
}

/* A new view, or once there are VIEW_LIMIT views the least recently used one. A view used in this tick is kept, as its
 * caller may still read it.
 */
ThreatModel::View* ThreatModel::AddView(int32_t risk_level, int32_t armor, int32_t caution_level) {
    View* result = nullptr;

    if (views.size() >= VIEW_LIMIT) {
        for (const auto& view : views) {
            if (view->used_tick != ThreatModel_Tick && (!result || view->used_order < result->used_order)) {
                result = view.get();
            }
        }
    }

    if (!result) {
        views.push_back(std::make_unique<View>());

        result = views.back().get();
        result->damage.assign(width * height, 0);
        result->columns.resize(width);

        for (int32_t grid_x = 0; grid_x < width; ++grid_x) {
            result->columns[grid_x] = &result->damage[grid_x * height];
        }
    }

    result->risk_level = risk_level;
    result->armor = armor;
    result->caution_level = caution_level;
    result->is_complete = false;

    return result;
}

/* The last change of the column among the inputs the view reads.
 */
uint32_t ThreatModel::GetColumnChange(const View& view, int32_t grid_x) const {
    uint32_t result = fire_changes[GetTargetClass(view.risk_level)][grid_x];

    if (view.caution_level > CAUTION_LEVEL_AVOID_REACTION_FIRE) {
        result = std::max(result, support_changes[grid_x]);
    }

    switch (view.risk_level) {
        case 4: {
            result = std::max(result, detection_changes[DETECTION_STEALTH_LAND][grid_x]);
            result = std::max(result, disabled_changes[grid_x]);
        } break;

        case 5: {
            result = std::max(result, detection_changes[DETECTION_STEALTH_LAND][grid_x]);
        } break;

        case 6:
        case 7: {
            result = std::max(result, detection_changes[DETECTION_STEALTH_SEA][grid_x]);
        } break;
    }

    if (IsMineBeliefRead(view.risk_level)) {
        result = std::max(result, belief_changes[grid_x]);
    }

    return result;
}

/* Computes the columns that changed since the view's last use, or every column of a new view.
 */
void ThreatModel::RefreshView(View& view, const int8_t* const* mine_map) {
    ClassTerms terms;
    bool has_terms = false;

    for (int32_t grid_x = 0; grid_x < width; ++grid_x) {
        if (!view.is_complete || GetColumnChange(view, grid_x) > view.built_sequence) {
            int16_t* const column = view.columns[grid_x];

            if (!has_terms) {
                MakeTerms(terms, GetTargetClass(view.risk_level), view.armor);

                has_terms = true;
            }

            for (int32_t grid_y = 0; grid_y < height; ++grid_y) {
                column[grid_y] = static_cast<int16_t>(
                    GetCellDamage(terms, view.risk_level, view.armor, view.caution_level, grid_x, grid_y, mine_map));
            }
        }
    }

    view.is_complete = true;
    view.built_sequence = change_sequence;
}

#if !defined(NDEBUG)
/* Debug builds compare one column of the view, another one at each use, with the model, which a missed change mark
 * would break.
 */
void ThreatModel::CheckView(const View& view, const int8_t* const* mine_map) const {
    const int32_t grid_x = static_cast<int32_t>(view_order % static_cast<uint32_t>(width));
    ClassTerms terms;

    MakeTerms(terms, GetTargetClass(view.risk_level), view.armor);

    for (int32_t grid_y = 0; grid_y < height; ++grid_y) {
        SDL_assert(view.columns[grid_x][grid_y] ==
                   GetCellDamage(terms, view.risk_level, view.armor, view.caution_level, grid_x, grid_y, mine_map));
    }
}
#endif

// the class of fire that can reach a unit of the threat maps' risk level
int32_t ThreatModel::GetTargetClass(int32_t risk_level) {
    int32_t result;

    switch (risk_level) {
        case 3: {
            result = CLASS_AIR;
        } break;

        case 6: {
            result = CLASS_SUBMARINE;
        } break;

        case 7: {
            result = CLASS_SEA;
        } break;

        default: {
            result = CLASS_LAND;
        } break;
    }

    return result;
}
