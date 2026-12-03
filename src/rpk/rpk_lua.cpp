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

#include "rpk_lua.hpp"

extern "C" {
#include "lauxlib.h"
#include "lua.h"
}

namespace Rpk {

static int AppendChunk(lua_State* /* lua */, const void* data, size_t size, void* user_data) {
    auto* const bytecode = static_cast<std::vector<uint8_t>*>(user_data);
    const auto* const bytes = static_cast<const uint8_t*>(data);

    bytecode->insert(bytecode->end(), bytes, bytes + size);

    return 0;
}

bool CompileLua(const std::string& source, const std::string& chunk_name, std::vector<uint8_t>& bytecode,
                std::string& error) {
    lua_State* const lua = luaL_newstate();

    if (!lua) {
        error = "out of memory";
        return false;
    }

    bool result = false;

    if (luaL_loadbufferx(lua, source.data(), source.size(), ("=" + chunk_name).c_str(), "t") == LUA_OK) {
        bytecode.clear();

        if (lua_dump(lua, AppendChunk, &bytecode, 0) == 0) {
            result = true;

        } else {
            error = chunk_name + ": cannot write bytecode";
        }

    } else {
        error = lua_tostring(lua, -1);
    }

    lua_close(lua);

    return result;
}

}  // namespace Rpk
