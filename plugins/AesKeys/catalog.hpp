#pragma once

#include <array>
#include <atomic>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <map>
#include <string>
#include <vector>

namespace aes_keys {
using Guid = std::array<std::uint8_t, 16>;
using Key = std::array<std::uint8_t, 32>;
using KeyMap = std::map<Guid, Key>;

enum class State { Unencrypted, Missing, Available, Verified, InvalidKey, Error };
struct Container {
    std::filesystem::path path;
    Guid guid{};
    bool encrypted{};
    State state{State::Error};
    std::string error;
    std::uint64_t index_offset{}, index_size{}, file_size{};
    std::filesystem::file_time_type modified{};
    std::array<std::uint8_t, 20> index_hash{};
    std::uint32_t entries{};
    bool pak{};
};
struct Catalog {
    std::vector<Container> containers;
    std::vector<std::string> scan_errors;
};
struct Counts {
    std::size_t keys{}, unique_keys{}, verified{}, missing{}, missing_guids{}, available{}, invalid{}, errors{}, plain{};
    bool complete{};
};
std::string GuidText(const Guid& guid);
std::string KeyText(const Key& key);
std::string PathText(const std::filesystem::path& path);
const char* StateId(State state) noexcept;
Catalog Discover(const std::filesystem::path& root, const std::atomic_bool& stopped);
// Queries only known container GUIDs. Values are retained between polls so keys
// that the engine later retires remain in this capture session.
bool Collect(Catalog& catalog, KeyMap& keys,
             const std::function<bool(const Guid&, Key&)>& query,
             const std::atomic_bool& stopped);
Counts Summarize(const Catalog& catalog, const KeyMap& keys);
std::string KeysJson(const KeyMap& keys);
std::string ReportJson(const Catalog& catalog, const KeyMap& keys,
                       const std::filesystem::path& root, std::string_view provider_error);
std::string MissingCsv(const Catalog& catalog);
} // namespace aes_keys
