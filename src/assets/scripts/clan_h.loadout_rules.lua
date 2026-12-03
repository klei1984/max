--[[
Copyright (c) 2025 M.A.X. Port Team

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.
]]

function max_clans_mission_loadout_clan_h(team, budget, get_default_loadout)
    local FACTORY_COST_PER_TURN = 3
    local ENGINEER_DEFAULT_TURNS_TO_BUILD = 6
    local units, cargos

    units, cargos = get_default_loadout(team, budget)

    local credits = (budget / 3) + FACTORY_COST_PER_TURN * ENGINEER_DEFAULT_TURNS_TO_BUILD
    local engineer_cost =
        max_get_current_unit_attribute(team, MAX_UNIT.ENGINEER, MAX_ATTRIBUTE.TURNS_TO_BUILD) * FACTORY_COST_PER_TURN
    local constructor_cost =
        max_get_current_unit_attribute(team, MAX_UNIT.CONSTRCT, MAX_ATTRIBUTE.TURNS_TO_BUILD) * FACTORY_COST_PER_TURN

    local can_build_engineer = max_is_buildable(team, MAX_UNIT.ENGINEER)
    local can_build_constructor = max_is_buildable(team, MAX_UNIT.CONSTRCT)

    while true do
        local added_unit = false

        if can_build_engineer and credits >= engineer_cost then
            table.insert(units, MAX_UNIT.ENGINEER)
            table.insert(cargos, 0)
            credits = credits - engineer_cost
            added_unit = true
        end

        if can_build_constructor and credits >= constructor_cost then
            table.insert(units, MAX_UNIT.CONSTRCT)
            table.insert(cargos, 0)
            credits = credits - constructor_cost
            added_unit = true
        end

        if not added_unit then
            break
        end
    end

    return units, cargos
end

max_clans_mission_loadout_registry["Clan H"] = max_clans_mission_loadout_clan_h
