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

#include "unitinfogroup.hpp"

#include "drawmap.hpp"
#include "game_manager.hpp"
#include "gfx.hpp"
#include "quickbuild.hpp"
#include "units_manager.hpp"

UnitInfoGroup::UnitInfoGroup(const Rect& bounds) : bounds1(bounds) {
    bounds2.ulx = ((bounds1.ulx << 16) / Gfx_MapScalingFactor) - Gfx_MapWindowUlx;
    bounds2.uly = ((bounds1.uly << 16) / Gfx_MapScalingFactor) - Gfx_MapWindowUly;
    bounds2.lrx = ((((bounds1.lrx - 1) << 16) / Gfx_MapScalingFactor) - Gfx_MapWindowUlx) + 1;
    bounds2.lry = ((((bounds1.lry - 1) << 16) / Gfx_MapScalingFactor) - Gfx_MapWindowUly) + 1;
}

Rect* UnitInfoGroup::GetBounds1() { return &bounds1; }

Rect* UnitInfoGroup::GetBounds2() { return &bounds2; }

bool UnitInfoGroup::IsRelevant(UnitInfo* unit) {
    return (unit->IsVisibleToTeam(GameManager_PlayerTeam) || GameManager_MaxSpy) &&
           (Gfx_ZoomLevel >= 8 || !(unit->flags & GROUND_COVER)) &&
           (unit->GetOrder() != ORDER_IDLE || unit == QuickBuild_PreviewUnit);
}

void UnitInfoGroup::RenderGroundUnit(UnitInfoGroup* group, UnitInfo* unit) { DrawMap_RenderUnit(group, unit); }

void UnitInfoGroup::RenderAirUnit(UnitInfoGroup* group, UnitInfo* unit) { DrawMap_RenderUnit(group, unit, false); }

/* An aircraft that stands on the ground follows its shadow at once.
 */
void UnitInfoGroup::RenderAirShadow(UnitInfoGroup* group, UnitInfo* unit) {
    DrawMap_RenderAirShadow(group, unit);

    if (!(unit->flags & HOVERING)) {
        DrawMap_RenderUnit(group, unit, false);
    }
}

/* Draws a unit in every area that it touches. This group holds all areas, and most units lie outside of it.
 */
void UnitInfoGroup::RenderUnit(std::vector<UnitInfoGroup>& groups, UnitInfo* unit, RenderFunction render) {
    if (unit->IsInGroupZone(this) && IsRelevant(unit)) {
        for (auto& group : groups) {
            if (unit->IsInGroupZone(&group)) {
                render(&group, unit);
            }
        }
    }
}

void UnitInfoGroup::RenderList(std::vector<UnitInfoGroup>& groups, SmartList<UnitInfo>* units) {
    for (auto it = units->Begin(), it_end = units->End(); it != it_end; ++it) {
        RenderUnit(groups, it->Get(), RenderGroundUnit);
    }
}

void UnitInfoGroup::RenderLists(std::vector<UnitInfoGroup>& groups) {
    RenderList(groups, &UnitsManager_GroundCoverUnits);
    RenderList(groups, &UnitsManager_MobileLandSeaUnits);
    RenderList(groups, &UnitsManager_StationaryUnits);
    const auto it2_end = UnitsManager_ParticleUnits.End();
    auto it2 = it2_end;

    for (auto it = UnitsManager_MobileAirUnits.Begin(), it_end = UnitsManager_MobileAirUnits.End(); it != it_end;
         ++it) {
        RenderUnit(groups, it->Get(), RenderAirShadow);
    }

    for (auto it = UnitsManager_ParticleUnits.Begin(), it_end = UnitsManager_ParticleUnits.End(); it != it_end; ++it) {
        if (((*it).flags & EXPLODING) && (*it).GetUnitType() != RKTSMOKE) {
            it2 = it;
            break;
        }

        RenderUnit(groups, it->Get(), RenderAirUnit);
    }

    for (auto it = UnitsManager_MobileAirUnits.Begin(), it_end = UnitsManager_MobileAirUnits.End(); it != it_end;
         ++it) {
        if ((*it).flags & HOVERING) {
            RenderUnit(groups, it->Get(), RenderAirUnit);
        }
    }

    for (; it2 != it2_end; ++it2) {
        RenderUnit(groups, it2->Get(), RenderAirUnit);
    }
}

void UnitInfoGroup::RenderUnits(std::vector<UnitInfoGroup>& groups) {
    if (!groups.empty()) {
        Rect bounds = groups.front().bounds1;

        for (auto& group : groups) {
            rect_min_bound(&bounds, &group.bounds1, &bounds);
        }

        UnitInfoGroup(bounds).RenderLists(groups);
    }
}
