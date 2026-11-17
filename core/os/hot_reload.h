#pragma once
#include <cxxabi.h>
#include <dlfcn.h>
#include <link.h>
#include <algorithm>
#include <array>
#include <atomic>
#include <charconv>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <deque>
#include <filesystem>
#include <format>
#include <functional>
#include <optional>
#include <sstream>
#include <string>
#include <string_view>
#include <thread>
#include <vector>
#include "core/debug/logger.h"
#include "scene2/components/component_ops.h"
#include "tools/reflector/runtime/type_registry.h"

namespace fs = std::filesystem;

struct HotReloadDesc {
    fs::path library;
    fs::path sources;
    std::string build_command;
    std::vector<fs::path> restart_libraries;
};

class HotReload {
public:
    using Filter = std::function<bool(const fs::path&)>;

    std::function<bool()> on_load;
    std::function<void()> on_unload;
    std::function<bool()> on_before_build;

    explicit HotReload(HotReloadDesc desc) : desc(std::move(desc)) {
        if (!this->desc.library.empty())
            copies_dir = this->desc.library.parent_path() / "hot_reload" / this->desc.library.stem();
    }
    ~HotReload() { stop(); }

    HotReload(const HotReload&) = delete;
    HotReload& operator=(const HotReload&) = delete;

    void watch(const fs::path& root, std::function<void()> on_change, Filter filter = any_file) {
        watches.emplace_back(root, std::move(filter), std::move(on_change));
    }

    bool start() {
        if (!desc.library.empty()) {
            if (!fs::exists(desc.library)) return open(desc.library.filename());

            fs::create_directories(copies_dir);
            loaded_copy = next_copy();
            if (loaded_copy.empty() || !open(loaded_copy)) return false;
        }

        watcher = std::thread([this]() { run(); });
        return true;
    }

    void stop() {
        watching = false;
        if (watcher.joinable()) watcher.join();

        close();
        if (!copies_dir.empty()) {
            std::error_code ec;
            fs::remove_all(copies_dir, ec);
        }
    }

    void update() {
        if (library_changed.exchange(false)) reload();
        for (Watch& watch : watches)
            if (watch.changed.exchange(false)) watch.on_change();
    }

    bool reload() {
        const fs::path next = next_copy();
        if (next.empty()) return false;

        close();
        if (open(next)) {
            remove_copy(loaded_copy);
            loaded_copy = next;
            return true;
        }

        LOG_ERROR("HotReload: keeping the previous {}", desc.library.filename().string());
        remove_copy(next);
        open(loaded_copy);
        return false;
    }

    template<typename T>
    T symbol(const char* name) const {
        T found = reinterpret_cast<T>(dlsym(handle, name));
        if (!found) LOG_ERROR("HotReload: {}", loader_error());
        return found;
    }

    static bool any_file(const fs::path&) { return true; }

    static bool is_source(const fs::path& path) {
        const fs::path extension = path.extension();
        return extension == ".cpp" || extension == ".h" || extension == ".hpp" || path.filename() == "meson.build";
    }

    static bool run_build(const std::string& command, std::string& output) {
        FILE* pipe = popen((command + " 2>&1").c_str(), "r");
        if (!pipe) return false;

        std::array<char, 4096> chunk;
        while (size_t read = std::fread(chunk.data(), 1, chunk.size(), pipe)) output.append(chunk.data(), read);
        return pclose(pipe) == 0;
    }

private:
    struct Watch {
        Watch(fs::path root, Filter filter, std::function<void()> on_change)
            : root(std::move(root)), filter(std::move(filter)), on_change(std::move(on_change)) {}

        fs::path root;
        Filter filter;
        std::function<void()> on_change;
        size_t stamp = 0;
        std::atomic<bool> changed = false;
    };

    struct BuildError {
        std::string file;
        int line = 0;
        std::string text;

        bool operator==(const BuildError&) const = default;
    };

    static constexpr auto poll_interval = std::chrono::milliseconds(200);
    static constexpr size_t raw_output_lines = 40;

    HotReloadDesc desc;
    std::deque<Watch> watches;

    void* handle = nullptr;
    link_map* handle_map = nullptr;
    int generation = 0;
    fs::path copies_dir;
    fs::path loaded_copy;

    std::thread watcher;
    std::atomic<bool> watching = true;
    std::atomic<bool> library_changed = false;

    fs::path next_copy() {
        fs::path copy = copies_dir / std::format("{}.{}.so", desc.library.stem().string(), generation++);
        std::error_code ec;
        fs::copy_file(desc.library, copy, fs::copy_options::overwrite_existing, ec);
        if (ec) {
            LOG_ERROR("HotReload: cannot copy library: {}", ec.message());
            return {};
        }
        return copy;
    }

    static void remove_copy(const fs::path& copy) {
        std::error_code ec;
        fs::remove(copy, ec);
    }

    bool open(const fs::path& path) {
        handle = dlopen(path.c_str(), RTLD_NOW | RTLD_LOCAL);
        if (!handle) {
            LOG_ERROR("HotReload: {}", loader_error());
            return false;
        }
        dlinfo(handle, RTLD_DI_LINKMAP, &handle_map);

        if (on_load && !on_load()) {
            close();
            return false;
        }
        return true;
    }

    void close() {
        if (!handle) return;
        if (on_unload) on_unload();

        std::erase_if(known_types(), [this](auto& type) { return is_inside_library(type.second); });
        std::erase_if(component_ops_registry(), [this](auto& ops) { return is_inside_library(ops.first); });

        dlclose(handle);
        handle = nullptr;
        handle_map = nullptr;
    }

    bool is_inside_library(const void* address) const {
        Dl_info info;
        link_map* owner = nullptr;
        return dladdr1(address, &info, reinterpret_cast<void**>(&owner), RTLD_DL_LINKMAP) && owner == handle_map;
    }

    static size_t stamp_of(const fs::path& root, const Filter& filter) {
        size_t stamp = 0;
        std::error_code ec;
        fs::recursive_directory_iterator it(root, ec), end;
        for (; !ec && it != end; it.increment(ec)) {
            std::error_code file_ec;
            if (!it->is_regular_file(file_ec) || !filter(it->path())) continue;
            const auto time = it->last_write_time(file_ec);
            if (!file_ec) stamp += time.time_since_epoch().count();
        }
        return stamp;
    }

    static fs::file_time_type write_time(const fs::path& path) {
        std::error_code ec;
        return fs::last_write_time(path, ec);
    }

    static std::string loader_error() {
        std::string message = dlerror();

        constexpr std::string_view undefined = "undefined symbol: ";
        const size_t found = message.rfind(undefined);
        if (found == std::string::npos) return message;

        const size_t start = found + undefined.size();
        const std::string symbol = message.substr(start, message.find(',', start) - start);

        int status = 0;
        char* demangled = abi::__cxa_demangle(symbol.c_str(), nullptr, nullptr, &status);
        if (status == 0) message.replace(start, symbol.size(), demangled);
        std::free(demangled);
        return message;
    }

    static std::optional<BuildError> parse_location(std::string_view location, const fs::path& build_dir) {
        auto take_number = [&location]() -> std::optional<int> {
            const size_t colon = location.rfind(':');
            if (colon == std::string_view::npos) return std::nullopt;

            int number = 0;
            const char* end = location.data() + location.size();
            auto [parsed, ec] = std::from_chars(location.data() + colon + 1, end, number);
            if (ec != std::errc{} || parsed != end) return std::nullopt;

            location.remove_suffix(location.size() - colon);
            return number;
        };

        const std::optional<int> last = take_number();
        if (!last) return std::nullopt;
        const std::optional<int> first = take_number();

        const fs::path file = location;
        const fs::path full = file.is_absolute() ? file : build_dir / file;
        return BuildError{ full.lexically_normal().lexically_proximate(fs::current_path()).string(), first.value_or(*last), {} };
    }

    static std::optional<BuildError> parse_error_line(const std::string& line, const fs::path& build_dir) {
        for (std::string_view marker : { ": fatal error: ", ": error: ", ": ERROR: " }) {
            const size_t found = line.find(marker);
            if (found == std::string::npos) continue;

            auto error = parse_location(std::string_view(line).substr(0, found), build_dir);
            if (error) error->text = line.substr(found + marker.size());
            return error;
        }

        constexpr auto npos = std::string::npos;
        if (line.find("undefined reference to") == npos && line.find("multiple definition of") == npos) return std::nullopt;

        const size_t section = line.find(":(");
        const size_t message = line.find("): ", section);
        if (section == std::string::npos || message == std::string::npos) return std::nullopt;

        auto error = parse_location(std::string_view(line).substr(0, section), build_dir);
        if (error) error->text = line.substr(message + 3);
        return error;
    }

    static std::string parse_note_line(const std::string& line, const fs::path& build_dir) {
        constexpr std::string_view marker = ": note: ";
        const size_t found = line.find(marker);
        if (found == std::string::npos) return {};

        const auto note = parse_location(std::string_view(line).substr(0, found), build_dir);
        if (!note) return {};
        return std::format("{}:{}: note: {}", note->file, note->line, line.substr(found + marker.size()));
    }

    static std::vector<BuildError> parse_build_errors(const std::string& output) {
        constexpr std::string_view entering = "ninja: Entering directory `";

        std::vector<BuildError> errors;
        fs::path build_dir;
        bool inside_error = false;

        std::istringstream lines(output);
        for (std::string line; std::getline(lines, line);) {
            if (line.starts_with(entering)) {
                build_dir = line.substr(entering.size(), line.size() - entering.size() - 1);
                continue;
            }

            if (line.starts_with(' ')) {
                if (inside_error) errors.back().text += "\n" + line;
                continue;
            }

            if (auto error = parse_error_line(line, build_dir)) {
                errors.push_back(std::move(*error));
                inside_error = true;
                continue;
            }

            const std::string note = inside_error ? parse_note_line(line, build_dir) : std::string{};
            if (note.empty()) inside_error = false;
            else errors.back().text += "\n" + note;
        }

        std::vector<BuildError> unique;
        for (BuildError& error : errors)
            if (std::find(unique.begin(), unique.end(), error) == unique.end()) unique.push_back(std::move(error));
        return unique;
    }

    static std::string_view last_lines(std::string_view output, size_t count) {
        size_t start = output.size();
        for (size_t i = 0; i <= count && start != 0; i++) {
            start = output.rfind('\n', start - 1);
            if (start == std::string_view::npos) return output;
        }
        return output.substr(start + 1);
    }

    void build() {
        if (on_before_build && !on_before_build()) {
            LOG_ERROR("HotReload: pre-build step failed, keeping what is running");
            return;
        }

        LOG_INFO("HotReload: building {}...", desc.library.filename().string());

        std::string output;
        if (run_build(desc.build_command, output)) {
            LOG_SUCCESS("HotReload: built {}", desc.library.filename().string());
            return;
        }

        const std::vector<BuildError> errors = parse_build_errors(output);
        for (const BuildError& error : errors)
            Logger::engine_log(Logger::LOG_ERROR, error.file.c_str(), error.line, "{}", error.text);

        if (errors.empty()) {
            LOG_ERROR("HotReload: build failed, keeping what is running:\n{}", last_lines(output, raw_output_lines));
            return;
        }
        LOG_INFO("HotReload: {} build error(s), keeping what is running", errors.size());
    }

    std::vector<fs::file_time_type> restart_times() const {
        std::vector<fs::file_time_type> times;
        for (const fs::path& library : desc.restart_libraries) times.push_back(write_time(library));
        return times;
    }

    void run() {
        const bool has_library = !desc.library.empty();
        const bool has_sources = has_library && !desc.sources.empty();

        for (Watch& watch : watches) watch.stamp = stamp_of(watch.root, watch.filter);
        size_t sources = has_sources ? stamp_of(desc.sources, is_source) : 0;
        fs::file_time_type library_time = has_library ? write_time(desc.library) : fs::file_time_type{};
        const std::vector<fs::file_time_type> restart_baseline = restart_times();

        while (watching) {
            std::this_thread::sleep_for(poll_interval);

            for (Watch& watch : watches) {
                const size_t current = stamp_of(watch.root, watch.filter);
                if (current != watch.stamp) {
                    watch.stamp = current;
                    watch.changed = true;
                }
            }

            if (!has_library) continue;

            if (has_sources) {
                const size_t current = stamp_of(desc.sources, is_source);
                if (current != sources) {
                    sources = current;
                    build();
                }
            }

            if (write_time(desc.library) == library_time) continue;

            std::this_thread::sleep_for(poll_interval);
            library_time = write_time(desc.library);

            if (restart_times() != restart_baseline)
                LOG_ERROR("HotReload: a dependency was rebuilt, restart the game to load this change");
            else
                library_changed = true;
        }
    }
};
