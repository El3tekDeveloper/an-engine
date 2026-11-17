#pragma once
#include "core/debug/logger.h"
#include "core/io/file_access.h"
#include "core/utils/string_utils.h"
#include "core/utils/uid.h"
#include <charconv>
#include <system_error>
#include "tools/reflector/runtime/type_registry.h"

class Resource {
public:
    virtual ~Resource() = default;

    UID get_uid() const { return uid; }
    void set_uuid(const UID& value) { uid = value; }

    const std::string& get_path() const { return path; }
    bool is_from_file() const { return !path.empty(); }

    template<typename T>
    static T* get(const std::string& path);

    template<typename T, typename... Args>
    static T* create(Args&&... args);

    template<typename Self>
    bool load(this Self& self, const std::string& path);

    template<typename Self>
    bool save(this Self& self, const std::string& path);

    template<typename Self>
    std::string to_inline(this const Self& self);

    template<typename Self>
    bool from_inline(this Self& self, std::string_view text);

    std::string path;

protected:
    UID uid = UID_INVALID;

    friend class ResourceManager;
};

namespace resource_file {

struct TextField {
    std::string name;
    Type* type = nullptr;
    void* value = nullptr;
};
using TextFields = std::vector<TextField>;

inline std::string_view unwrap(std::string_view str) {
    if (str.size() < 2 || str.front() != '[' || str.back() != ']') return {};
    return str.substr(1, str.size() - 2);
}

inline bool is_inline(std::string_view inner) {
    return inner.size() >= 2 && inner.front() == '{' && inner.back() == '}';
}

inline std::optional<std::vector<std::pair<std::string, std::string>>> parse_inline(std::string_view text) {
    if (!is_inline(text)) return std::nullopt;

    std::vector<std::pair<std::string, std::string>> entries;
    std::string_view body = text.substr(1, text.size() - 2);
    if (body.find_first_not_of(' ') == std::string_view::npos) return entries;

    for (std::string_view part : split_top_level(body)) {
        size_t colon = part.find(':');
        if (colon == std::string_view::npos) return std::nullopt;
        entries.emplace_back(trim(std::string(part.substr(0, colon))), trim(std::string(part.substr(colon + 1))));
    }
    return entries;
}

inline std::string fields_to_inline(const TextFields& fields) {
    std::string out = "{";
    for (size_t i = 0; i < fields.size(); ++i) {
        if (i) out += ", ";
        out += fields[i].name + ": " + fields[i].type->to_string_value(fields[i].value);
    }
    return out + "}";
}

inline bool assign_field(const TextFields& fields, const std::string& name, const std::string& value, std::string_view owner) {
    for (const TextField& field : fields) {
        if (field.name != name) continue;
        if (field.type->from_string_value(value, field.value)) return true;
        LOG_ERROR("Failed to parse '{}' for '{}' in '{}'", value, name, owner);
        return false;
    }
    LOG_ERROR("Unknown field '{}' in '{}'", name, owner);
    return true;
}

inline bool fields_from_inline(const TextFields& fields, std::string_view text, std::string_view owner) {
    auto entries = parse_inline(text);
    if (!entries) {
        LOG_ERROR("Malformed inline resource for '{}': {}", owner, text);
        return false;
    }
    bool ok = true;
    for (const auto& [name, value] : *entries) ok &= assign_field(fields, name, value, owner);
    return ok;
}

inline bool write_file(const std::string& path, UID uid, const TextFields& fields) {
    std::ostringstream out;
    out << "[resource uid=\"" << (uid == UID_INVALID ? make_uid(path) : uid) << "\"]\n\n";
    for (const TextField& field : fields)
        out << field.name << " = " << field.type->to_string_value(field.value) << "\n";

    if (!IO::write_file(path, out.str())) {
        LOG_ERROR("Failed to write resource '{}'", path);
        return false;
    }
    return true;
}

inline bool read_file(const std::string& path, const TextFields& fields, UID* uid = nullptr) {
    if (!IO::exists(path)) {
        LOG_ERROR("Resource file '{}' does not exist", path);
        return false;
    }

    std::istringstream in(IO::read_file(path));
    std::string line;
    bool ok = true;
    UID file_uid = UID_INVALID;
    while (std::getline(in, line)) {
        if (line.starts_with("[resource")) {
            size_t first = line.find('"');
            size_t last = line.rfind('"');
            if (first != std::string::npos && last > first) {
                std::string_view digits = std::string_view(line).substr(first + 1, last - first - 1);
                auto [end, ec] = std::from_chars(digits.data(), digits.data() + digits.size(), file_uid);
                if (ec != std::errc() || end != digits.data() + digits.size()) file_uid = UID_INVALID;
            }
            continue;
        }

        size_t equal = line.find('=');
        if (equal == std::string::npos) continue;
        ok &= assign_field(fields, trim(line.substr(0, equal)), trim(line.substr(equal + 1)), path);
    }

    if (uid) *uid = file_uid != UID_INVALID ? file_uid : make_uid(path);
    return ok;
}

inline TextFields reflected_fields(TypeClass* type, const void* object) {
    TextFields fields;
    for (Field& field : type->get_fields()) {
        if (!field.is_valid()) continue;
        void* value = const_cast<std::byte*>(reinterpret_cast<const std::byte*>(object)) + field.offset;
        fields.push_back({ field.name, field.type, value });
    }
    return fields;
}

template<typename T>
TextFields reflected_fields(const T& object) {
    return reflected_fields(get_class<T>(), &object);
}

template<typename T>
TextFields fields_of(const T& object) {
    if constexpr (requires { object.text_fields(); }) return object.text_fields();
    else return reflected_fields(object);
}

inline std::string base64_encode(const std::vector<unsigned char>& bytes) {
    static constexpr char table[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string out;
    out.reserve((bytes.size() + 2) / 3 * 4);
    for (size_t i = 0; i < bytes.size(); i += 3) {
        uint32_t chunk = bytes[i] << 16;
        if (i + 1 < bytes.size()) chunk |= bytes[i + 1] << 8;
        if (i + 2 < bytes.size()) chunk |= bytes[i + 2];

        out += table[(chunk >> 18) & 63];
        out += table[(chunk >> 12) & 63];
        out += i + 1 < bytes.size() ? table[(chunk >> 6) & 63] : '=';
        out += i + 2 < bytes.size() ? table[chunk & 63] : '=';
    }
    return out;
}

inline bool base64_decode(std::string_view text, std::vector<unsigned char>& out) {
    auto value = [](char c) -> int {
        if (c >= 'A' && c <= 'Z') return c - 'A';
        if (c >= 'a' && c <= 'z') return c - 'a' + 26;
        if (c >= '0' && c <= '9') return c - '0' + 52;
        if (c == '+') return 62;
        if (c == '/') return 63;
        return -1;
    };

    out.clear();
    if (text.size() % 4 != 0) return false;
    out.reserve(text.size() / 4 * 3);
    for (size_t i = 0; i < text.size(); i += 4) {
        uint32_t chunk = 0;
        int padding = 0;
        for (size_t j = 0; j < 4; ++j) {
            char c = text[i + j];
            if (c == '=') { ++padding; chunk <<= 6; continue; }
            int v = value(c);
            if (v < 0 || padding) return false;
            chunk = (chunk << 6) | static_cast<uint32_t>(v);
        }
        out.push_back(static_cast<unsigned char>(chunk >> 16));
        if (padding < 2) out.push_back(static_cast<unsigned char>(chunk >> 8));
        if (padding < 1) out.push_back(static_cast<unsigned char>(chunk));
    }
    return true;
}

template<typename T>
std::string to_string(const T& resource) {
    if (!resource.path.empty()) return "[" + resource.path + "]";
    return "[" + resource.to_inline() + "]";
}

template<typename T>
struct Loader {
    static inline T* (*load)(const std::string&) = nullptr;
};

template<typename T>
T* resolve(std::string_view str) {
    std::string_view inner = unwrap(str);
    if (inner.empty()) return nullptr;

    if (!is_inline(inner)) {
        std::string path(inner);
        return Loader<T>::load ? Loader<T>::load(path) : Resource::get<T>(path);
    }

    T* resource = Resource::create<T>();
    if (!resource || !resource->from_inline(inner)) return nullptr;
    return resource;
}

template<typename T>
void bind(T* (*load)(const std::string&) = nullptr) {
    Type* type = get_type<T>();
    if (!type) {
        LOG_ERROR("resource_file::bind: type is not registered");
        return;
    }
    Loader<T>::load = load;
    type->set_to_string([](const void* p) -> std::string { return to_string(*static_cast<const T*>(p)); });
    type->set_resolve([](std::string_view str) -> void* { return resolve<T>(str); });
}

}

template<typename Self>
bool Resource::load(this Self& self, const std::string& file_path) {
    if (!resource_file::read_file(file_path, resource_file::fields_of(self), &self.uid)) return false;
    self.path = file_path;
    return true;
}

template<typename Self>
bool Resource::save(this Self& self, const std::string& file_path) {
    if (self.uid == UID_INVALID) self.uid = make_uid(file_path);
    if (!resource_file::write_file(file_path, self.uid, resource_file::fields_of(self))) return false;
    self.path = file_path;
    return true;
}

template<typename Self>
std::string Resource::to_inline(this const Self& self) {
    return resource_file::fields_to_inline(resource_file::fields_of(self));
}

template<typename Self>
bool Resource::from_inline(this Self& self, std::string_view text) {
    return resource_file::fields_from_inline(resource_file::fields_of(self), text, type_name<Self>());
}
