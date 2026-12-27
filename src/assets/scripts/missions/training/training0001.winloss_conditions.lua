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

local team_status

team_status = MAX_VICTORY_STATE.PENDING

if
    max_has_materials(MAX_TEAM.RED, MAX_CARGO_TYPE.RAW) < 1 or
    max_has_materials(MAX_TEAM.RED, MAX_CARGO_TYPE.FUEL) < 1 or
    max_count_ready_units(MAX_TEAM.RED, MAX_UNIT.ADUMP) <= 0
 then
    if
        max_count_ready_units(MAX_TEAM.RED, MAX_UNIT.MININGST) > 0 and
        max_count_ready_units(MAX_TEAM.RED, MAX_UNIT.ENGINEER) > 0
    then
        team_status = MAX_VICTORY_STATE.PENDING
    else
        team_status = MAX_VICTORY_STATE.LOST
    end
else
    team_status = MAX_VICTORY_STATE.WON
end

return team_status
