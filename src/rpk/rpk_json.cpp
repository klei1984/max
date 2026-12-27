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

#include "rpk_json.hpp"

#include <unicode/bytestream.h>
#include <unicode/normalizer2.h>
#include <unicode/stringpiece.h>

#include <algorithm>
#include <iterator>
#include <nlohmann/json-schema.hpp>
#include <set>

#include "rpk_res.hpp"

namespace Rpk {

static constexpr char SchemaType[] = "schema";
static constexpr char MetaSchema[] = "http://json-schema.org/draft-07/schema#";

/* Parser callback that notes the first key that an object defines twice. */
struct KeyObserver {
    std::vector<std::set<std::string>>& levels;
    std::string& duplicate;

    bool operator()(const int depth, const Json::parse_event_t event, Json& parsed) const {
        if (event == Json::parse_event_t::object_start) {
            levels.resize(depth + 1);
            levels[depth].clear();

        } else if (event == Json::parse_event_t::key) {
            const std::string key = parsed.get<std::string>();

            if (!levels[depth - 1].insert(key).second && duplicate.empty()) {
                duplicate = key;
            }
        }

        return true;
    }
};

/* Keeps the first error of a validation. */
class SchemaErrors : public nlohmann::json_schema::basic_error_handler {
public:
    void error(const nlohmann::json::json_pointer& place, const nlohmann::json& instance,
               const std::string& message) override {
        if (text.empty()) {
            text = (place.empty() ? "" : place.to_string() + ": ") + message;
        }

        basic_error_handler::error(place, instance, message);
    }

    std::string text;
};

struct JsonReader::Schema {
    explicit Schema(nlohmann::json_schema::format_checker format_checker)
        : validator(nullptr, std::move(format_checker)) {}

    nlohmann::json_schema::json_validator validator;
};

/* A schema's references and patterns are tried when it is loaded, the formats that the draft gives them add nothing. */
static void AcceptFormat(const std::string&, const std::string&) {}

JsonReader::JsonReader() = default;

JsonReader::~JsonReader() = default;

bool IsLanguageTag(const std::string& tag) {
    return std::find(std::begin(LanguageTags), std::end(LanguageTags), tag) != std::end(LanguageTags);
}

bool ParseJsonName(const std::filesystem::path& path, JsonName& name, std::string& error) {
    const std::string stem = path.stem().generic_string();
    std::vector<std::string> fields;
    size_t start = 0;

    for (size_t dot = stem.find('.'); dot != std::string::npos; dot = stem.find('.', start)) {
        fields.push_back(stem.substr(start, dot - start));
        start = dot + 1;
    }

    fields.push_back(stem.substr(start));

    name = JsonName{};

    if (path.extension() != ".json" || fields.size() > 3 ||
        std::find(fields.begin(), fields.end(), "") != fields.end()) {
        error = "JSON files are named [<tag>.][<name>.]<type>.json";
        return false;
    }

    name.type = fields.back();

    if (fields.size() == 3) {
        name.tag = fields[0];
        name.name = fields[1];

    } else if (fields.size() == 2) {
        (IsLanguageTag(fields[0]) ? name.tag : name.name) = fields[0];
    }

    if (!name.tag.empty() && !IsLanguageTag(name.tag)) {
        error = "'" + name.tag + "' is no language of the game";
        return false;
    }

    return true;
}

static bool ParseJson(const std::vector<uint8_t>& data, Json& content, std::string& error) {
    std::vector<std::set<std::string>> levels;
    std::string duplicate;

    try {
        content = Json::parse(data.begin(), data.end(), KeyObserver{levels, duplicate});

    } catch (const Json::parse_error& e) {
        error = e.what();
        return false;
    }

    if (!duplicate.empty()) {
        error = "key '" + duplicate + "' is defined twice";
        return false;
    }

    return true;
}

static bool Normalize(Json& node, const icu::Normalizer2& normalizer, std::string& error) {
    UErrorCode status = U_ZERO_ERROR;

    if (node.is_string()) {
        const std::string text = node.get<std::string>();

        if (!normalizer.isNormalizedUTF8(text, status) && U_SUCCESS(status)) {
            std::string normalized;
            icu::StringByteSink<std::string> sink(&normalized);

            normalizer.normalizeUTF8(0, text, sink, nullptr, status);
            node = normalized;
        }

    } else if (node.is_structured()) {
        for (Json& value : node) {
            if (!Normalize(value, normalizer, error)) {
                return false;
            }
        }
    }

    if (U_FAILURE(status)) {
        error = std::string("no normal form: ") + u_errorName(status);
        return false;
    }

    return true;
}

const JsonReader::Schema* JsonReader::GetSchema(const std::filesystem::path& path, const Json& content,
                                                std::string& error) {
    JsonName name;

    if (!ParseJsonName(path, name, error)) {
        return nullptr;
    }

    const std::string expected =
        (name.type == SchemaType) ? MetaSchema : name.type + (name.tag.empty() ? "" : "_text") + ".schema.json";
    const std::string reference = (content.is_object() && content.contains("$schema") && content["$schema"].is_string())
                                      ? content["$schema"].get<std::string>()
                                      : "";
    const std::filesystem::path schema_path = (name.type == SchemaType)
                                                  ? std::filesystem::path(reference)
                                                  : (path.parent_path() / reference).lexically_normal();

    if ((name.type == SchemaType) ? reference != expected : schema_path.filename() != expected) {
        error = "'$schema' has to name " + expected;
        return nullptr;
    }

    const auto it = schemas.find(schema_path);

    if (it != schemas.end()) {
        return it->second.get();
    }

    auto schema = std::make_unique<Schema>((name.type == SchemaType) ? AcceptFormat : nullptr);

    try {
        if (name.type == SchemaType) {
            schema->validator.set_root_schema(nlohmann::json_schema::draft7_schema_builtin);

        } else {
            const Json* const root = Read(schema_path, error);

            if (!root) {
                return nullptr;
            }

            schema->validator.set_root_schema(nlohmann::json(*root));
        }

    } catch (const std::exception& e) {
        error = schema_path.generic_string() + ": " + e.what();
        return nullptr;
    }

    return schemas.emplace(schema_path, std::move(schema)).first->second.get();
}

const Json* JsonReader::Read(const std::filesystem::path& path, std::string& error) {
    const std::filesystem::path normal_path = path.lexically_normal();
    const auto it = files.find(normal_path);

    if (it != files.end()) {
        return &it->second;
    }

    std::vector<uint8_t> data;

    if (!ReadFile(normal_path, data, error)) {
        return nullptr;
    }

    UErrorCode status = U_ZERO_ERROR;
    const icu::Normalizer2* const normalizer = icu::Normalizer2::getNFCInstance(status);
    const std::string place = normal_path.generic_string() + ": ";
    Json content;

    if (U_FAILURE(status)) {
        error = std::string("no normalizer: ") + u_errorName(status);
        return nullptr;
    }

    if (!ParseJson(data, content, error) || !Normalize(content, *normalizer, error)) {
        error = place + error;
        return nullptr;
    }

    const Schema* const schema = GetSchema(normal_path, content, error);

    if (!schema) {
        error = place + error;
        return nullptr;
    }

    SchemaErrors errors;

    schema->validator.validate(nlohmann::json(content), errors);

    if (errors) {
        error = place + errors.text;
        return nullptr;
    }

    return &files.emplace(normal_path, std::move(content)).first->second;
}

std::vector<std::filesystem::path> JsonReader::GetPaths() const {
    std::vector<std::filesystem::path> paths;

    for (const auto& file : files) {
        paths.push_back(file.first);
    }

    return paths;
}

}  // namespace Rpk
