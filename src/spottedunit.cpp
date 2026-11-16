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

#include "spottedunit.hpp"

#include <algorithm>
#include <cstdlib>

#include "game_manager.hpp"
#include "resource_manager.hpp"

static bool SpottedUnit_IsDisabled(const UnitInfo& unit) {
    return unit.GetOrder() == ORDER_DISABLE || (unit.GetOrder() == ORDER_IDLE && unit.GetPriorOrder() == ORDER_DISABLE);
}

// how far from its target an attacker of these values can stand
static int32_t SpottedUnit_GetAreaReach(UnitValues* values) {
    return values->GetAttribute(ATTRIB_RANGE) + values->GetAttribute(ATTRIB_ATTACK_RADIUS);
}

// the distance from the middle of the sector to its farthest cells
static int32_t SpottedUnit_GetAreaRadius(int32_t reach) { return (reach * 5713 + 9999) / 10000 + 1; }

SpottedUnit::SpottedUnit(UnitInfo* unit_, uint16_t team_) {
    unit = unit_;

    team = team_;

    unit_type = unit_->GetUnitType();
    unit_team = unit_->team;
    unit_id = unit_->GetId();

    visible_to_team = unit_->IsVisibleToTeam(team_);

    last_position.x = unit_->grid_x;
    last_position.y = unit_->grid_y;

    last_seen_turn = GameManager_TurnCounter;

    if (visible_to_team) {
        TakeSnapshot();

    } else {
        TakeFullStrengthSnapshot(unit_->GetBaseValues());
    }
}

// an attacker that the team did not see: the team knows its type and the direction of the shot, not which unit fired
// or from where, so the record holds no unit and sits in the middle of the area the shot can have come from
SpottedUnit::SpottedUnit(UnitInfo* attacker, uint16_t team_, Point center) {
    team = team_;

    unit_type = attacker->GetUnitType();
    unit_team = attacker->team;
    unit_id = UnitInfo::NO_ID;

    visible_to_team = false;

    last_position = center;

    last_seen_turn = GameManager_TurnCounter;

    TakeFullStrengthSnapshot(attacker->GetBaseValues());

    observed_flags |= OBSERVED_AREA;
}

SpottedUnit::SpottedUnit(SmartFileReader& file) { FileLoad(file); }

SpottedUnit::~SpottedUnit() {}

// a V70 save holds no snapshot, so the record counts as seen at the load turn, as the unit is now if the team sees it
// and at full strength otherwise; a record whose unit died out of sight has no unit, only its type, team and id
void SpottedUnit::FileLoad(SmartFileReader& file) {
    static_assert(sizeof(SpottedUnit::visible_to_team) == sizeof(uint8_t));

    unit = dynamic_cast<UnitInfo*>(file.ReadObject());
    file.Read(team);
    file.Read(visible_to_team);
    file.Read(last_position);

    if (file.GetFormat() == SmartFileFormat::V70) {
        last_seen_turn = GameManager_TurnCounter;

        if (unit->IsVisibleToTeam(team)) {
            TakeSnapshot();

        } else {
            TakeFullStrengthSnapshot(unit->GetBaseValues());
        }

        unit_type = unit->GetUnitType();
        unit_team = unit->team;
        unit_id = unit->GetId();

    } else {
        file.Read(last_seen_turn);
        file.Read(observed_hits);
        file.Read(observed_speed);
        file.Read(observed_ammo);
        file.Read(observed_shots);
        file.Read(observed_flags);
        file.Read(observed_disabled_turns);
        observed_values = dynamic_cast<UnitValues*>(file.ReadObject());
        file.Read(unit_type);
        file.Read(unit_team);
        file.Read(unit_id);
    }
}

void SpottedUnit::FileSave(SmartFileWriter& file) {
    const ResourceID type = GetUnitType();
    const uint16_t owner = GetUnitTeam();
    const uint32_t id = GetUnitId();

    file.WriteObject(unit.Get());
    file.Write(team);
    file.Write(visible_to_team);
    file.Write(last_position);
    file.Write(last_seen_turn);
    file.Write(observed_hits);
    file.Write(observed_speed);
    file.Write(observed_ammo);
    file.Write(observed_shots);
    file.Write(observed_flags);
    file.Write(observed_disabled_turns);
    file.WriteObject(&*observed_values);
    file.Write(type);
    file.Write(owner);
    file.Write(id);
}

// what the team sees of the unit now
void SpottedUnit::TakeSnapshot() {
    observed_values = unit->GetBaseValues();
    observed_hits = unit->hits;
    observed_speed = unit->speed;
    observed_ammo = unit->ammo;
    observed_shots = unit->shots;
    observed_flags = 0;
    observed_disabled_turns = unit->disabled_turns_remaining;

    if (unit->GetOrder() == ORDER_IDLE) {
        observed_flags |= OBSERVED_IDLE;
    }

    if (SpottedUnit_IsDisabled(*unit)) {
        observed_flags |= OBSERVED_DISABLED;
    }

    if (unit->GetOrder() == ORDER_BUILD) {
        observed_flags |= OBSERVED_BUILDING;
    }
}

// a unit that the team has not seen counts with the full hits, ammo, shots and speed of its values
void SpottedUnit::TakeFullStrengthSnapshot(UnitValues* values) {
    observed_values = values;
    observed_hits = observed_values->GetAttribute(ATTRIB_HITS);
    observed_speed = observed_values->GetAttribute(ATTRIB_SPEED);
    observed_ammo = observed_values->GetAttribute(ATTRIB_AMMO);
    observed_shots = observed_values->GetAttribute(ATTRIB_ROUNDS);
    observed_flags = 0;
    observed_disabled_turns = 0;
}

int32_t SpottedUnit::GetTurnsSinceSeen() const { return GameManager_TurnCounter - last_seen_turn; }

Task* SpottedUnit::GetTask() const { return task.Get(); }

void SpottedUnit::SetTask(Task* task_) { task = task_; }

Point SpottedUnit::GetLastPosition() const {
    // a unit in sight is where it stands, one out of sight where the team saw it last
    if (IsVisible()) {
        return Point(unit->grid_x, unit->grid_y);
    }

    return last_position;
}

int32_t SpottedUnit::GetLastPositionX() const { return GetLastPosition().x; }

int32_t SpottedUnit::GetLastPositionY() const { return GetLastPosition().y; }

// the cells the unit takes where the team saw it last
void SpottedUnit::GetLastBounds(Rect* bounds) const {
    const Point position = GetLastPosition();
    const int32_t size = (GetUnitFlags() & BUILDING) ? 2 : 1;

    rect_init(bounds, position.x, position.y, position.x + size, position.y + size);
}

void SpottedUnit::UpdatePosition() {
    last_position.x = unit->grid_x;
    last_position.y = unit->grid_y;
}

// the unit came into or left the team's sight where it stands now, so the team saw it last as it is now; a report of
// an attacker the team does not see keeps the snapshot
void SpottedUnit::SetVisible(bool visible) {
    visible_to_team = visible;
    last_seen_turn = GameManager_TurnCounter;

    UpdatePosition();

    if (!visible || unit->IsVisibleToTeam(team)) {
        TakeSnapshot();
    }
}

// the unit died out of sight, so the team does not know of it: the record keeps its type, team and id with the
// snapshot, and stays until it is forgotten or disproved
void SpottedUnit::DropUnit() {
    unit_type = unit->GetUnitType();
    unit_team = unit->team;
    unit_id = unit->GetId();

    unit = nullptr;
}

bool SpottedUnit::IsArea() const { return (observed_flags & OBSERVED_AREA) != 0; }

// the area record covers the cells its attacker can have fired from, as seen from its middle
int32_t SpottedUnit::GetAreaRadius() const {
    return IsArea() ? SpottedUnit_GetAreaRadius(SpottedUnit_GetAreaReach(observed_values.Get())) : 0;
}

bool SpottedUnit::IsWithinArea(Point site) const {
    const int32_t radius = GetAreaRadius();
    const int32_t distance_x = site.x - last_position.x;
    const int32_t distance_y = site.y - last_position.y;

    return distance_x * distance_x + distance_y * distance_y <= radius * radius;
}

// another shot of the same kind came from about the same area, so the area moves to where that shot came from
void SpottedUnit::MoveArea(Point center) {
    last_position = center;
    last_seen_turn = GameManager_TurnCounter;
}

// the middle of the 45 degree sector the shot came from, half the attacker's reach away from the hit cell
Point SpottedUnit::GetAreaCenter(UnitInfo* attacker, Point site) {
    const int32_t reach = SpottedUnit_GetAreaReach(attacker->GetBaseValues());
    const int32_t distance_x = attacker->grid_x - site.x;
    const int32_t distance_y = attacker->grid_y - site.y;
    const int32_t step_x = (distance_x > 0) - (distance_x < 0);
    const int32_t step_y = (distance_y > 0) - (distance_y < 0);
    Point center = site;

    if (std::abs(distance_y) * 1000 <= std::abs(distance_x) * 414) {
        center.x += step_x * ((reach + 1) / 2);

    } else if (std::abs(distance_x) * 1000 <= std::abs(distance_y) * 414) {
        center.y += step_y * ((reach + 1) / 2);

    } else {
        const int32_t offset = (reach * 35355 + 50000) / 100000;

        center.x += step_x * offset;
        center.y += step_y * offset;
    }

    center.x = std::clamp<int32_t>(center.x, 0, ResourceManager_MapSize.x - 1);
    center.y = std::clamp<int32_t>(center.y, 0, ResourceManager_MapSize.y - 1);

    return center;
}

// the unit while it lives, nullptr after it died out of sight and for an area record
UnitInfo* SpottedUnit::GetUnit() const { return unit.Get(); }

// the unit for reads of its current state, which the team may make only while it sees the unit
UnitInfo* SpottedUnit::GetVisibleUnit() const {
    SDL_assert(IsVisible());

    return unit.Get();
}

bool SpottedUnit::IsVisible() const { return unit && unit->IsVisibleToTeam(team); }

ResourceID SpottedUnit::GetUnitType() const { return unit ? unit->GetUnitType() : unit_type; }

uint16_t SpottedUnit::GetUnitTeam() const { return unit ? unit->team : unit_team; }

uint32_t SpottedUnit::GetUnitFlags() const {
    return unit ? unit->flags : ResourceManager_GetUnit(unit_type).GetFlags();
}

uint32_t SpottedUnit::GetUnitId() const { return unit ? unit->GetId() : unit_id; }

bool SpottedUnit::IsStealthy() const {
    return unit ? unit->IsStealthy() : UnitInfo_IsStealthy(unit_type, last_position);
}

int32_t SpottedUnit::GetNormalRateBuildCost() const {
    return UnitInfo_GetNormalRateBuildCost(GetUnitType(), GetUnitFlags(), GetValues());
}

int32_t SpottedUnit::GetLastSeenTurn() const { return IsVisible() ? GameManager_TurnCounter : last_seen_turn; }

int32_t SpottedUnit::GetHits() const { return IsVisible() ? unit->hits : observed_hits; }

int32_t SpottedUnit::GetAmmo() const { return IsVisible() ? unit->ammo : observed_ammo; }

// the owner's turn start gives a unit its rounds again, as far as its ammo goes; turns are counted by rounds, so in turn
// based play a unit can count as refreshed before its owner's turn comes
int32_t SpottedUnit::GetShots() const {
    int32_t result;

    if (IsVisible()) {
        result = unit->shots;

    } else if (GetTurnsSinceSeen() > 0) {
        result = std::min(observed_values->GetAttribute(ATTRIB_ROUNDS), static_cast<int32_t>(observed_ammo));

    } else {
        result = observed_shots;
    }

    return result;
}

// the owner's turn start gives a unit its full speed again
int32_t SpottedUnit::GetSpeed() const {
    int32_t result;

    if (IsVisible()) {
        result = unit->speed;

    } else if (GetTurnsSinceSeen() > 0) {
        result = observed_values->GetAttribute(ATTRIB_SPEED);

    } else {
        result = observed_speed;
    }

    return result;
}

bool SpottedUnit::IsIdle() const {
    return IsVisible() ? unit->GetOrder() == ORDER_IDLE : (observed_flags & OBSERVED_IDLE) != 0;
}

bool SpottedUnit::IsBuilding() const {
    return IsVisible() ? unit->GetOrder() == ORDER_BUILD : (observed_flags & OBSERVED_BUILDING) != 0;
}

// each turn start of the owner counts a disable down by one turn, but an alien unit stays disabled
bool SpottedUnit::IsDisabled() const {
    bool result;

    if (IsVisible()) {
        result = SpottedUnit_IsDisabled(*unit);

    } else {
        result = (observed_flags & OBSERVED_DISABLED) &&
                 (GetUnitTeam() == PLAYER_TEAM_ALIEN || GetTurnsSinceSeen() < observed_disabled_turns);
    }

    return result;
}

// turns since the team saw the unit in which it could move, so a disable seen on it delays them
int32_t SpottedUnit::GetTurnsFreeToMove() const {
    int32_t result;

    if (IsVisible() || IsDisabled()) {
        result = 0;

    } else if (observed_flags & OBSERVED_DISABLED) {
        result = GetTurnsSinceSeen() - observed_disabled_turns;

    } else {
        result = GetTurnsSinceSeen();
    }

    return result;
}

UnitValues* SpottedUnit::GetValues() const { return IsVisible() ? unit->GetBaseValues() : observed_values.Get(); }

int32_t SpottedUnit::GetAttackRange() const { return UnitInfo_GetAttackRange(GetValues()); }

uint16_t SpottedUnit::GetTeam() const { return team; }
