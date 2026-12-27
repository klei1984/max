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

#ifndef RPK_JSON_HPP
#define RPK_JSON_HPP

#include <filesystem>
#include <map>
#include <memory>
#include <nlohmann/json.hpp>
#include <string>
#include <vector>

namespace Rpk {

using Json = nlohmann::ordered_json;

/* The languages of the game: ICU locale IDs in lower case. */
inline constexpr const char* LanguageTags[] = {
    "en_us", "en_gb", "en_au", "ru_ru", "es_es", "es_419", "pt_br", "pt_pt",      "de_de", "fr_fr", "pl_pl",
    "tr_tr", "uk_ua", "it_it", "cs_cz", "sk_sk", "hu_hu",  "sr_rs", "sr_latn_rs", "bg_bg", "nl_nl",
};

/* Every other language falls back to this one in the end. */
inline constexpr char BaseLanguage[] = "en_us";

/* <type>.json and <name>.<type>.json hold data, <tag>.<type>.json and <tag>.<name>.<type>.json its text in one
 * language. The only object of a type has no name. */
struct JsonName {
    std::string tag;
    std::string name;
    std::string type;
};

[[nodiscard]] bool IsLanguageTag(const std::string& tag);
[[nodiscard]] bool ParseJsonName(const std::filesystem::path& path, JsonName& name, std::string& error);

/* Reads the JSON files of the source tree, each one once. Every file has to match the schema of its type, which it
 * names, and its strings come in Unicode normalization form C. */
class JsonReader {
public:
    JsonReader();
    ~JsonReader();

    /* The content stays valid as long as the reader, nullptr on failure. */
    [[nodiscard]] const Json* Read(const std::filesystem::path& path, std::string& error);

    /* Every file read so far, schemas included. */
    [[nodiscard]] std::vector<std::filesystem::path> GetPaths() const;

private:
    struct Schema;

    [[nodiscard]] const Schema* GetSchema(const std::filesystem::path& path, const Json& content, std::string& error);

    std::map<std::filesystem::path, Json> files;
    std::map<std::filesystem::path, std::unique_ptr<Schema>> schemas;
};

}  // namespace Rpk

#endif /* RPK_JSON_HPP */
