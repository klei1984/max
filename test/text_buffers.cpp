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

#include <gtest/gtest.h>

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <string_view>
#include <vector>

struct TextBuffersToken {
    std::string_view text;
    int64_t line;
};

/* A function or an array that a source file may use. Without a name the file may use them all. */
struct TextBuffersPlace {
    std::string_view file;
    std::string_view name;
};

/* The texts of the game are of type std::string, std::format writes numbers into them, and nothing cuts them by bytes.
 */
static constexpr std::string_view TextBuffers_OldNames[] = {
    "SmartString",   "sprintf",         "snprintf",       "vsprintf",    "vsnprintf",      "SDL_snprintf",
    "SDL_vsnprintf", "strcpy",          "strncpy",        "strcat",      "strncat",        "SDL_strlcpy",
    "SDL_strlcat",   "SDL_utf8strlcpy", "strcasecmp",     "strncasecmp", "SDL_strcasecmp", "SDL_strncasecmp",
    "stricmp",       "strnicmp",        "Text_AppendUtf8"};

static constexpr TextBuffersPlace TextBuffers_AllowedPlaces[] = {
    /* a crash handler must not use the heap */
    {"crash_reporter.cpp", ""},
    {"crash_reporter.hpp", ""},
    /* std::format takes three times as long for the many records of this log */
    {"order_log.cpp", "buffer"},
    {"order_log.cpp", "vsnprintf"},
    /* the library fills them */
    {"transport_udp_default.cpp", "lan_address"},
    {"transport_udp_default.cpp", "peer_ip"},
    {"transport_udp_default.cpp", "reserved_port"},
    {"transport_udp_default.cpp", "wan_address"},
    /* headers of files */
    {"flicsmgr.cpp", "reserved"},
    {"flicsmgr.cpp", "reserved2"},
    {"flicsmgr.cpp", "reserved3"},
    {"menu.cpp", "map_type"},
    {"resource_manager.cpp", "id"},
    {"resource_manager.cpp", "tag"},
    {"sound_manager.cpp", "chunk_id"},
    /* bytes and flags, no texts */
    {"net_packet.cpp", "char"},
    {"networkmenu.hpp", "team_in_save_file"},
    {"networkmenu.hpp", "team_jar_in_use"},
    {"saveload.cpp", "char"},
    {"saveloadmenu.cpp", "team_types"},
    /* the old C library of windows and buttons */
    {"interface.c", "character"},
    {"interface.c", "sprintf"},
};

static bool TextBuffers_IsNameCharacter(const char character) {
    return std::isalnum(static_cast<unsigned char>(character)) || character == '_';
}

/* The names, numbers and signs of a source file, without its comments and literals. */
static std::vector<TextBuffersToken> TextBuffers_GetTokens(const std::string_view source) {
    std::vector<TextBuffersToken> result;
    int64_t line{1};

    for (size_t position = 0; position < source.size();) {
        const char character = source[position];
        const std::string_view rest = source.substr(position);
        size_t length{1};

        if (rest.starts_with("//")) {
            length = rest.find('\n');

        } else if (rest.starts_with("/*")) {
            length = rest.find("*/", 2);
            length = (length == std::string_view::npos) ? length : length + 2;

        } else if (character == '"' || character == '\'') {
            while (length < rest.size() && rest[length] != character) {
                length += (rest[length] == '\\') ? 2 : 1;
            }

            ++length;

        } else if (TextBuffers_IsNameCharacter(character)) {
            const bool is_number = std::isdigit(static_cast<unsigned char>(character));

            while (length < rest.size() &&
                   (TextBuffers_IsNameCharacter(rest[length]) || (is_number && rest[length] == '\''))) {
                ++length;
            }

            result.push_back({rest.substr(0, length), line});

        } else if (!std::isspace(static_cast<unsigned char>(character))) {
            result.push_back({rest.substr(0, length), line});
        }

        length = std::min(length, rest.size());
        line += std::count(rest.begin(), rest.begin() + static_cast<std::ptrdiff_t>(length), '\n');
        position += length;
    }

    return result;
}

/* The name of the old function or type, or of the array of characters, that starts at the token, or an empty text. An
 * array on the heap has no name of its own. Constants are no buffers.
 */
static std::string_view TextBuffers_GetOldName(const std::vector<TextBuffersToken>& tokens, const size_t index) {
    const std::string_view text = tokens[index].text;
    const std::string_view before = (index > 0) ? tokens[index - 1].text : std::string_view();
    std::string_view result;

    if (std::ranges::find(TextBuffers_OldNames, text) != std::ranges::end(TextBuffers_OldNames)) {
        result = text;

    } else if (text == "char" && index + 2 < tokens.size() && before != "const" && before != "constexpr") {
        if (tokens[index + 1].text == "[" && before != "<") {
            result = text;

        } else if (TextBuffers_IsNameCharacter(tokens[index + 1].text.front()) && tokens[index + 2].text == "[") {
            result = tokens[index + 1].text;
        }
    }

    return result;
}

static bool TextBuffers_IsAllowed(const std::string_view file, const std::string_view name) {
    bool result{false};

    for (const TextBuffersPlace& place : TextBuffers_AllowedPlaces) {
        result = result || (place.file == file && (place.name.empty() || place.name == name));
    }

    return result;
}

static std::vector<std::string> TextBuffers_GetFaults(const std::string& file, const std::string_view source) {
    const std::vector<TextBuffersToken> tokens = TextBuffers_GetTokens(source);
    std::vector<std::string> result;

    for (size_t i = 0; i < tokens.size(); ++i) {
        const std::string_view name = TextBuffers_GetOldName(tokens, i);

        if (!name.empty() && !TextBuffers_IsAllowed(file, name)) {
            result.push_back(file + ":" + std::to_string(tokens[i].line) + " " + std::string(name));
        }
    }

    return result;
}

TEST(TextBuffersTest, FindsWhatTheGameNoLongerUses) {
    const std::vector<std::string> expected{"a.cpp:3 text", "a.cpp:4 sprintf", "a.cpp:6 char", "a.cpp:7 strncpy"};

    EXPECT_EQ(TextBuffers_GetFaults(
                  "a.cpp",
                  "// char comment[8];\n"
                  "/* sprintf(comment);\n */ char text[90];\n"
                  "sprintf(text, \"strcat \\\" %i\", 1'000);\n"
                  "static constexpr char Name[] = \"char name[8];\"; const char* names[4]; char sign = '\"';\n"
                  "char* buffer = new (std::nothrow) char[size];\n"
                  "auto bytes = std::make_unique<char[]>(size); std::strncpy(buffer, text, 8);\n"),
              expected);
}

/* A text belongs in a std::string. An array that holds none, or that has to stay, gets a line in the list above. */
TEST(TextBuffersTest, TheGameHasNone) {
    size_t file_count{0};

    for (const auto& entry : std::filesystem::recursive_directory_iterator(MAX_TESTS_SOURCES)) {
        const std::string extension = entry.path().extension().string();

        if (extension == ".c" || extension == ".cpp" || extension == ".h" || extension == ".hpp") {
            std::ifstream stream(entry.path(), std::ios::binary);
            const std::string source{std::istreambuf_iterator<char>(stream), std::istreambuf_iterator<char>()};

            EXPECT_EQ(TextBuffers_GetFaults(entry.path().filename().string(), source), std::vector<std::string>());

            ++file_count;
        }
    }

    EXPECT_GT(file_count, 400u);
}
