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

#include "rpk_texts.hpp"

#include <algorithm>
#include <iterator>
#include <set>

namespace Rpk {

/* Paths have to fit the archives of later versions. */
static constexpr size_t MaxPathSize = 63;

struct TextType {
    const char* type;
    bool has_names;
};

static constexpr TextType TextTypes[] = {
    {"language", false}, {"help", false}, {"subtitle", true}, {"unit", true}, {"clan", true}, {"mission", true},
};

/* What a language can lack, and how a summary calls it. */
struct ItemType {
    const char* type;
    const char* items;
};

static constexpr ItemType ItemTypes[] = {
    {"language", "messages"}, {"help", "help texts"}, {"subtitle", "subtitles"}, {"unit", "units"},
    {"gender", "genders"},    {"form", "noun forms"}, {"clan", "clans"},         {"mission", "missions"},
};

/* What describes a file and not its object. */
static constexpr const char* HeaderKeys[] = {"$schema", "author", "copyright", "license", "tag", "id"};

/* What the index of the languages holds. */
static constexpr const char* LanguageKeys[] = {"name", "fallback", "complete"};

static constexpr const char* StoryBlocks[] = {"intro", "victory", "defeat"};

static const TextType* FindTextType(const std::string& type) {
    for (const TextType& text_type : TextTypes) {
        if (type == text_type.type) {
            return &text_type;
        }
    }

    return nullptr;
}

static bool IsValidPath(const std::string& path) {
    for (const char c : path) {
        if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_' || c == '.' || c == '/')) {
            return false;
        }
    }

    return path.size() <= MaxPathSize;
}

static bool ListJsonFiles(const std::filesystem::path& folder, std::vector<std::filesystem::path>& files,
                          std::vector<std::filesystem::path>& scanned, std::string& error) {
    std::error_code code;
    std::filesystem::recursive_directory_iterator it(folder, code);

    scanned.push_back(folder);

    while (!code && it != std::filesystem::recursive_directory_iterator()) {
        if (it->is_directory()) {
            scanned.push_back(it->path());

        } else if (it->path().extension() == ".json") {
            files.push_back(it->path());
        }

        it.increment(code);
    }

    if (code) {
        error = "cannot read folder '" + folder.generic_string() + "'";
        return false;
    }

    std::sort(files.begin(), files.end());

    return true;
}

/* Checks what the file name says of the content, and gives the id of the object. */
static bool CheckName(const JsonName& name, const Json& content, std::string& id, std::string& error) {
    const TextType* const text_type = FindTextType(name.type);

    if (!text_type) {
        error = "objects of type '" + name.type + "' have no texts";
        return false;
    }

    if (!text_type->has_names && !name.name.empty()) {
        error = "'" + name.name + "' is no language of the game";
        return false;
    }

    if (text_type->has_names && name.name.empty()) {
        error = "the name of the object is missing";
        return false;
    }

    if (!name.tag.empty() && (!content.contains("tag") || content["tag"] != name.tag)) {
        error = "'tag' differs from the file name";
        return false;
    }

    id.clear();

    if (text_type->has_names) {
        if (!content.contains("id") || !content["id"].is_string()) {
            error = "the object needs an 'id'";
            return false;
        }

        id = content["id"].get<std::string>();
    }

    return true;
}

static bool AddFile(const std::filesystem::path& path, const Json& content, TextObjects& objects, std::string& error) {
    JsonName name;
    std::string id;

    if (!ParseJsonName(path, name, error) || !CheckName(name, content, id, error)) {
        return false;
    }

    auto& siblings = objects[name.type];

    if (name.tag.empty()) {
        const auto [it, inserted] = siblings.try_emplace(id);

        if (!inserted) {
            error = "'" + it->second.path.generic_string() + "' has the same id";
            return false;
        }

        it->second.path = path;
        it->second.data = &content;

    } else {
        const std::string data_name = (name.name.empty() ? "" : name.name + ".") + name.type + ".json";
        const auto it = siblings.find(id);

        if (it == siblings.end() || it->second.path != path.parent_path() / data_name) {
            error = "no '" + data_name + "' with the same id beside the text";
            return false;
        }

        it->second.texts[name.tag] = &content;
    }

    return true;
}

bool LoadTextObjects(const std::filesystem::path& base_dir, const std::vector<std::string>& folders, JsonReader& reader,
                     TextObjects& objects, std::vector<std::filesystem::path>& scanned, std::string& error) {
    std::vector<std::filesystem::path> texts;

    objects.clear();

    for (const std::string& folder : folders) {
        std::vector<std::filesystem::path> files;

        if (!ListJsonFiles((base_dir / folder).lexically_normal(), files, scanned, error)) {
            return false;
        }

        for (const auto& path : files) {
            const std::string relative_path = path.lexically_relative(base_dir.lexically_normal()).generic_string();
            JsonName name;

            if (!IsValidPath(relative_path)) {
                error = relative_path + ": use lowercase ASCII and at most " + std::to_string(MaxPathSize) + " bytes";
                return false;
            }

            if (!ParseJsonName(path, name, error)) {
                error = relative_path + ": " + error;
                return false;
            }

            const Json* const content = reader.Read(path, error);

            if (!content) {
                return false;
            }

            if (!name.tag.empty()) {
                texts.push_back(path);

            } else if (!AddFile(path, *content, objects, error)) {
                error = relative_path + ": " + error;
                return false;
            }
        }
    }

    for (const auto& path : texts) {
        const Json* const content = reader.Read(path, error);

        if (!content) {
            return false;
        }

        if (!AddFile(path, *content, objects, error)) {
            error = path.generic_string() + ": " + error;
            return false;
        }
    }

    return true;
}

static Json WithoutHeader(const Json& content) {
    Json result = content;

    for (const char* const key : HeaderKeys) {
        result.erase(key);
    }

    return result;
}

Json MergeObjects(const std::map<std::string, TextObject>& objects) {
    Json result = Json::object();

    for (const auto& [id, object] : objects) {
        result[id] = WithoutHeader(*object.data);
    }

    return result;
}

/* The items of an object that a language has to have a text for, or the ones that a text file of the object has. */
static std::set<std::string> ListItems(const std::string& type, const std::string& id, const Json& content) {
    std::set<std::string> items;

    if (type == "language") {
        for (const auto& item : content.at(content.contains("messages") ? "messages" : "arguments").items()) {
            items.insert(item.key());
        }

    } else if (type == "help") {
        for (const auto& section : content.at("help").items()) {
            for (const auto& entry : section.value().items()) {
                items.insert(section.key() + "/" + entry.key());
            }
        }

    } else {
        items.insert(id);

        for (const char* const block : StoryBlocks) {
            if (type == "mission" && content.contains(block)) {
                items.insert(id + "/" + block);
            }
        }
    }

    return items;
}

/* The items that an object may have without a sign of them in its data. The base language shows which ones it has. */
static std::set<std::string> ListBaseItems(const std::string& type, const std::string& id, const Json& text) {
    std::set<std::string> items;

    if (type == "unit") {
        for (const char* const key : {"description", "tutorial_description"}) {
            if (text.contains(key)) {
                items.insert(id + "/" + key);
            }
        }

    } else if (type == "language" && text.contains("nouns")) {
        for (const auto& item : text.at("nouns").items()) {
            items.insert("nouns/" + item.key());
        }
    }

    return items;
}

/* The items of an object that neither the language nor another variant of it has a text for. */
static std::set<std::string> ListMissingItems(const std::string& type, const std::string& id, const TextObject& object,
                                              const std::vector<std::string>& variants) {
    std::set<std::string> items = ListItems(type, id, *object.data);
    const auto base = object.texts.find(BaseLanguage);

    if (base != object.texts.end()) {
        items.merge(ListBaseItems(type, id, *base->second));
    }

    for (const std::string& variant : variants) {
        const auto text = object.texts.find(variant);

        if (text != object.texts.end()) {
            for (const std::string& item : ListItems(type, id, *text->second)) {
                items.erase(item);
            }

            for (const std::string& item : ListBaseItems(type, id, *text->second)) {
                items.erase(item);
            }
        }
    }

    /* Without a text file every item of the object is missing, one line says it. */
    if (items.contains(id)) {
        items = {id};
    }

    return items;
}

/* True if a text file has anything to translate. */
static bool HasWords(const Json& node) {
    if (node.is_string()) {
        return !node.get<std::string>().empty();
    }

    if (node.is_structured()) {
        for (const Json& value : node) {
            if (HasWords(value)) {
                return true;
            }
        }
    }

    return false;
}

static std::string GetLanguagePart(const std::string& tag) { return tag.substr(0, tag.find('_')); }

/* The language and its fallbacks as far as they are variants of the same language. */
static bool ListVariants(const TextObject& languages, const std::string& tag, std::vector<std::string>& variants,
                         std::string& error) {
    std::vector<std::string> chain{tag};

    variants.clear();

    while (chain.back() != BaseLanguage) {
        const auto it = languages.texts.find(chain.back());
        const std::string fallback = (it != languages.texts.end() && it->second->contains("fallback"))
                                         ? it->second->at("fallback").get<std::string>()
                                         : "";

        if (!languages.texts.contains(fallback) || std::find(chain.begin(), chain.end(), fallback) != chain.end()) {
            error = "the fallbacks of " + tag + " do not end in " + BaseLanguage;
            return false;
        }

        chain.push_back(fallback);
    }

    for (const std::string& variant : chain) {
        if (GetLanguagePart(variant) != GetLanguagePart(tag)) {
            break;
        }

        variants.push_back(variant);
    }

    return true;
}

static bool CheckCatalog(const Json& catalog, std::string& error) {
    for (const auto& key : catalog.at("retired")) {
        if (catalog.at("arguments").contains(key.get<std::string>())) {
            error = "message " + key.get<std::string>() + " is retired";
            return false;
        }
    }

    if (catalog.contains("context")) {
        for (const auto& item : catalog.at("context").items()) {
            if (!catalog.at("arguments").contains(item.key())) {
                error = "message " + item.key() + " has a context only";
                return false;
            }
        }
    }

    return true;
}

/* Every voice speaks the same cues at times of its own, and every language has a caption for each cue. */
static bool CheckCaptions(const TextObject& object, std::string& error) {
    const Json& tracks = object.data->at("tracks");
    const size_t cues = tracks.at("en").size();

    for (const auto& track : tracks.items()) {
        if (track.value().size() != cues) {
            error = "the voice " + track.key() + " has " + std::to_string(track.value().size()) + " cues, not " +
                    std::to_string(cues);
            return false;
        }
    }

    for (const auto& [tag, text] : object.texts) {
        if (text->at("captions").size() != cues) {
            error =
                tag + " has " + std::to_string(text->at("captions").size()) + " captions, not " + std::to_string(cues);
            return false;
        }
    }

    return true;
}

static bool CheckObject(const std::string& type, const std::string& id, const TextObject& object, std::string& error) {
    const std::set<std::string> items = ListItems(type, id, *object.data);
    const auto base = object.texts.find(BaseLanguage);
    std::set<std::string> base_items;

    if (base != object.texts.end()) {
        base_items = ListBaseItems(type, id, *base->second);
    }

    for (const auto& [tag, text] : object.texts) {
        for (const std::string& item : ListItems(type, id, *text)) {
            if (!items.contains(item)) {
                error = tag + " has a text for '" + item + "', which the data lacks";
                return false;
            }
        }

        for (const std::string& item : ListBaseItems(type, id, *text)) {
            if (!base_items.contains(item)) {
                error = tag + " has a text for '" + item + "', which " + BaseLanguage + " lacks";
                return false;
            }
        }
    }

    if (type == "subtitle") {
        return CheckCaptions(object, error);
    }

    return type != "language" || CheckCatalog(*object.data, error);
}

/* A noun has only the gender and the forms that the grammar of its language declares. What it lacks of them is listed,
 * but the forms only if the base language has some for it, as no message names the other nouns. */
static bool CheckNoun(const std::string& tag, const Json& grammar, const std::string& id, const Json& noun,
                      const Json& base_noun, std::vector<MissingText>& missing, std::string& error) {
    const Json genders = grammar.value("genders", Json::array());
    const Json forms = grammar.value("forms", Json::object());
    const Json noun_forms = noun.value("forms", Json::object());

    if (noun.contains("gender") && std::find(genders.begin(), genders.end(), noun.at("gender")) == genders.end()) {
        error = "the gender " + noun.at("gender").get<std::string>() + " of '" + id + "' is none of " + tag;
        return false;
    }

    for (const auto& item : noun_forms.items()) {
        if (!forms.contains(item.key())) {
            error = "the form " + item.key() + " of '" + id + "' is none of " + tag;
            return false;
        }
    }

    if (!genders.empty() && !noun.contains("gender")) {
        missing.push_back({tag, "gender", id});
    }

    for (const auto& item : forms.items()) {
        if (base_noun.contains("forms") && !noun_forms.contains(item.key())) {
            missing.push_back({tag, "form", id + "/" + item.key()});
        }
    }

    return true;
}

/* Checks the nouns of a language: the units, and the other things that its messages name. */
static bool CheckNouns(const TextObjects& objects, const std::string& tag, std::vector<MissingText>& missing,
                       std::string& error) {
    const TextObject& messages = objects.at("language").begin()->second;
    const Json grammar = messages.texts.at(tag)->value("grammar", Json::object());
    const Json nouns = messages.texts.at(tag)->value("nouns", Json::object());
    const auto units = objects.find("unit");

    for (const auto& item : nouns.items()) {
        const Json& base_noun = messages.texts.at(BaseLanguage)->at("nouns").at(item.key());

        if (!CheckNoun(tag, grammar, item.key(), item.value(), base_noun, missing, error)) {
            return false;
        }
    }

    if (units != objects.end()) {
        for (const auto& [id, object] : units->second) {
            const auto text = object.texts.find(tag);

            if (text != object.texts.end() &&
                !CheckNoun(tag, grammar, id, *text->second, *object.texts.at(BaseLanguage), missing, error)) {
                return false;
            }
        }
    }

    return true;
}

bool CheckTexts(const TextObjects& objects, std::vector<MissingText>& missing, std::string& error) {
    const auto languages = objects.find("language");

    missing.clear();

    if (languages == objects.end() || !languages->second.begin()->second.texts.contains(BaseLanguage)) {
        error = std::string("the messages in ") + BaseLanguage + " are missing";
        return false;
    }

    const TextObject& messages = languages->second.begin()->second;

    for (const auto& [type, siblings] : objects) {
        for (const auto& [id, object] : siblings) {
            for (const auto& text : object.texts) {
                if (!messages.texts.contains(text.first)) {
                    error = object.path.generic_string() + ": " + text.first + " has no messages";
                    return false;
                }
            }

            if (!CheckObject(type, id, object, error)) {
                error = object.path.generic_string() + ": " + error;
                return false;
            }
        }
    }

    for (const char* const tag : LanguageTags) {
        std::vector<std::string> variants;

        if (!messages.texts.contains(tag)) {
            continue;
        }

        if (!ListVariants(messages, tag, variants, error)) {
            return false;
        }

        for (const auto& [type, siblings] : objects) {
            for (const auto& [id, object] : siblings) {
                const std::set<std::string> items = ListMissingItems(type, id, object, variants);

                if (tag == std::string(BaseLanguage) && !items.empty()) {
                    error = object.path.generic_string() + ": " + tag + " lacks the text of '" + *items.begin() + "'";
                    return false;
                }

                if (!items.empty() && HasWords(WithoutHeader(*object.texts.at(BaseLanguage)))) {
                    for (const std::string& item : items) {
                        missing.push_back({tag, type, item});
                    }
                }
            }
        }

        if (!CheckNouns(objects, tag, missing, error)) {
            return false;
        }

        if (tag == std::string(BaseLanguage) && !missing.empty()) {
            error = std::string(tag) + " lacks the " + missing.front().type + " '" + missing.front().item + "'";
            return false;
        }
    }

    return true;
}

Json BuildLanguageIndex(const TextObjects& objects) {
    const TextObject& messages = objects.at("language").begin()->second;
    Json index = Json::array();

    for (const char* const tag : LanguageTags) {
        const auto it = messages.texts.find(tag);

        if (it != messages.texts.end()) {
            Json language = Json::object();

            language["tag"] = tag;

            for (const char* const key : LanguageKeys) {
                if (it->second->contains(key)) {
                    language[key] = it->second->at(key);
                }
            }

            index.push_back(std::move(language));
        }
    }

    return index;
}

Json MergeTexts(const TextObjects& objects, const std::string& tag) {
    Json result = Json::object();

    for (const auto& [type, siblings] : objects) {
        for (const auto& [id, object] : siblings) {
            const auto it = object.texts.find(tag);

            if (it == object.texts.end()) {
                continue;
            }

            Json text = WithoutHeader(*it->second);

            if (type == "language") {
                for (const char* const key : LanguageKeys) {
                    text.erase(key);
                }
            }

            (id.empty() ? result[type] : result[type][id]) = std::move(text);
        }
    }

    return result;
}

std::vector<std::string> SummarizeMissingTexts(const std::vector<MissingText>& missing) {
    std::vector<std::string> lines;

    for (const char* const tag : LanguageTags) {
        std::string line;

        for (const ItemType& item_type : ItemTypes) {
            size_t count = 0;

            for (const MissingText& text : missing) {
                count += (text.tag == tag && text.type == item_type.type) ? 1 : 0;
            }

            if (count > 0) {
                line += (line.empty() ? std::string(tag) + " lacks " : ", ") + std::to_string(count) + " " +
                        item_type.items;
            }
        }

        if (!line.empty()) {
            lines.push_back(line);
        }
    }

    return lines;
}

}  // namespace Rpk
