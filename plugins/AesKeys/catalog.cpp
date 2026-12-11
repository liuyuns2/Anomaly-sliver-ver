#include "catalog.hpp"

#include <windows.h>
#include <bcrypt.h>
#include <algorithm>
#include <cstring>
#include <cstdio>
#include <fstream>
#include <limits>
#include <set>
#include <span>
#include <stdexcept>

namespace aes_keys {
namespace {
using Bytes = std::vector<std::uint8_t>;
constexpr std::uint64_t MaxIndex = 64ULL * 1024 * 1024;
constexpr std::uint32_t MaxEntries = 4 * 1024 * 1024;
constexpr auto None = std::numeric_limits<std::uint32_t>::max();

template<class T> T Get(std::span<const std::uint8_t> data, std::size_t offset) {
    if (offset > data.size() || sizeof(T) > data.size() - offset)
        throw std::runtime_error("truncated container metadata");
    T value; std::memcpy(&value, data.data() + offset, sizeof(value)); return value;
}
Bytes Range(const std::filesystem::path& path, std::uint64_t at, std::uint64_t size,
            std::uint64_t file_size) {
    if (size > MaxIndex || at > file_size || size > file_size - at)
        throw std::runtime_error("container index is outside the file or exceeds 64 MiB");
    std::ifstream stream(path, std::ios::binary);
    if (!stream) throw std::runtime_error("cannot open container");
    stream.seekg(static_cast<std::streamoff>(at));
    Bytes bytes(static_cast<std::size_t>(size));
    if (size && !stream.read(reinterpret_cast<char*>(bytes.data()), static_cast<std::streamsize>(size)))
        throw std::runtime_error("cannot read container index");
    return bytes;
}
struct Algorithm {
    BCRYPT_ALG_HANDLE handle{};
    explicit Algorithm(LPCWSTR name) {
        if (BCryptOpenAlgorithmProvider(&handle, name, nullptr, 0) < 0)
            throw std::runtime_error("Windows crypto provider unavailable");
    }
    ~Algorithm() { if (handle) BCryptCloseAlgorithmProvider(handle, 0); }
    Algorithm(const Algorithm&) = delete;
};
struct CryptoKey {
    BCRYPT_KEY_HANDLE handle{};
    ~CryptoKey() { if (handle) BCryptDestroyKey(handle); }
};
void Decrypt(Bytes& bytes, const Key& key) {
    if (bytes.empty() || bytes.size() % 16) throw std::runtime_error("invalid AES block size");
    Algorithm algorithm(BCRYPT_AES_ALGORITHM); CryptoKey aes;
    if (BCryptSetProperty(algorithm.handle, BCRYPT_CHAINING_MODE,
            reinterpret_cast<PUCHAR>(const_cast<wchar_t*>(BCRYPT_CHAIN_MODE_ECB)),
            sizeof(BCRYPT_CHAIN_MODE_ECB), 0) < 0 ||
        BCryptGenerateSymmetricKey(algorithm.handle, &aes.handle, nullptr, 0,
            const_cast<PUCHAR>(key.data()), static_cast<ULONG>(key.size()), 0) < 0)
        throw std::runtime_error("cannot initialize AES-256 ECB");
    ULONG written{};
    if (BCryptDecrypt(aes.handle, bytes.data(), static_cast<ULONG>(bytes.size()),
            nullptr, nullptr, 0, bytes.data(), static_cast<ULONG>(bytes.size()), &written, 0) < 0 ||
        written != bytes.size()) throw std::runtime_error("AES decryption failed");
}
std::array<std::uint8_t, 20> Sha1(std::span<const std::uint8_t> bytes) {
    Algorithm algorithm(BCRYPT_SHA1_ALGORITHM);
    std::array<std::uint8_t, 20> hash{};
    if (BCryptHash(algorithm.handle, nullptr, 0, const_cast<PUCHAR>(bytes.data()),
            static_cast<ULONG>(bytes.size()), hash.data(), static_cast<ULONG>(hash.size())) < 0)
        throw std::runtime_error("cannot hash container index");
    return hash;
}
Container Inspect(const std::filesystem::path& path) {
    Container c; c.path = path;
    c.file_size = std::filesystem::file_size(path);
    c.modified = std::filesystem::last_write_time(path);
    auto extension = path.extension().wstring();
    std::transform(extension.begin(), extension.end(), extension.begin(), ::towlower);
    c.pak = extension == L".pak";
    if (c.pak) {
        // FPakInfo v8/v10/v11 serialization: GUID, encrypted flag, magic,
        // version, index offset/size, SHA1, and five 32-byte codec names.
        // Frozen v9 has a different format and is deliberately unsupported.
        if (c.file_size < 221) throw std::runtime_error("truncated pak footer");
        const auto footer = Range(path, c.file_size - 221, 221, c.file_size);
        const auto version = Get<std::uint32_t>(footer, 21);
        if (Get<std::uint32_t>(footer, 17) != 0x5a6f12e1 ||
            (version != 8 && version != 10 && version != 11))
            throw std::runtime_error("unsupported pak footer (expected v8, v10 or v11)");
        if (footer[16] > 1) throw std::runtime_error("invalid pak encryption flag");
        std::copy_n(footer.begin(), 16, c.guid.begin());
        c.encrypted = footer[16] != 0;
        c.index_offset = Get<std::uint64_t>(footer, 25);
        c.index_size = Get<std::uint64_t>(footer, 33);
        std::copy_n(footer.begin() + 41, 20, c.index_hash.begin());
        const auto aligned = (c.index_size + 15) & ~15ULL;
        if (!c.index_size || c.index_size > MaxIndex || c.index_offset > c.file_size - 221 ||
            (c.encrypted ? aligned : c.index_size) > c.file_size - 221 - c.index_offset)
            throw std::runtime_error("invalid pak index range");
    } else {
        const auto h = Range(path, 0, 144, c.file_size);
        if (std::memcmp(h.data(), "-==--==--==--==-", 16) || h[16] < 5 || h[16] > 8 ||
            Get<std::uint32_t>(h, 20) != 144 || Get<std::uint32_t>(h, 32) != 12)
            throw std::runtime_error("unsupported IoStore header (expected v5-v8)");
        c.entries = Get<std::uint32_t>(h, 24);
        const auto blocks = Get<std::uint32_t>(h, 28);
        const auto methods = Get<std::uint32_t>(h, 36), method_size = Get<std::uint32_t>(h, 40);
        const auto seeds = Get<std::uint32_t>(h, 84), overflow = Get<std::uint32_t>(h, 96);
        if (c.entries > MaxEntries || blocks > MaxEntries || seeds > MaxEntries || overflow > MaxEntries ||
            methods > 64 || method_size > 256 || (methods && !method_size))
            throw std::runtime_error("invalid IoStore table dimensions");
        std::copy_n(h.begin() + 64, 16, c.guid.begin());
        c.encrypted = (h[80] & 2) != 0;
        c.index_size = Get<std::uint32_t>(h, 48);
        c.index_offset = 144 + std::uint64_t(c.entries) * 22 +
            std::uint64_t(seeds + overflow) * 4 + std::uint64_t(blocks) * 12 +
            std::uint64_t(methods) * method_size;
        if (h[80] & 4) {
            const auto signature_size = Get<std::uint32_t>(Range(path, c.index_offset, 4, c.file_size), 0);
            if (signature_size > 4096) throw std::runtime_error("invalid IoStore signature size");
            c.index_offset += 4 + std::uint64_t(signature_size) * 2 + std::uint64_t(blocks) * 20;
        }
        if (!(h[80] & 8)) c.index_size = 0;
        if (c.index_size > MaxIndex || c.index_offset > c.file_size || c.index_size > c.file_size - c.index_offset ||
            (c.encrypted && c.index_size % 16)) throw std::runtime_error("invalid IoStore directory range");
    }
    c.state = c.encrypted ? State::Missing : State::Unencrypted;
    return c;
}
// FIoDirectoryIndexResource is an independently serialized format, not a game
// object layout. Validate every array and reference before accepting a key.
bool DirectoryValid(std::span<const std::uint8_t> bytes, std::uint32_t chunk_count) {
    try {
        std::size_t pos{};
        const auto number = [&]() { const auto n = Get<std::uint32_t>(bytes, pos); pos += 4; return n; };
        const auto string = [&]() {
            const auto n = static_cast<std::int32_t>(number());
            if (!n || n == INT32_MIN) throw std::runtime_error("empty directory string");
            const std::uint64_t size = n < 0 ? std::uint64_t(-std::int64_t(n)) * 2 : n;
            if (size > 1024 * 1024 || pos > bytes.size() || size > bytes.size() - pos ||
                bytes[pos + size - 1] || (n < 0 && bytes[pos + size - 2]))
                throw std::runtime_error("invalid directory string");
            pos += static_cast<std::size_t>(size);
        };
        string();
        const auto directories = number(); const auto directory_at = pos;
        if (!directories || directories > MaxEntries || std::uint64_t(directories) * 16 > bytes.size() - pos) return false;
        pos += std::size_t(directories) * 16;
        const auto files = number(); const auto file_at = pos;
        if (files > MaxEntries || std::uint64_t(files) * 12 > bytes.size() - pos) return false;
        pos += std::size_t(files) * 12;
        const auto names = number();
        if (names > MaxEntries || std::uint64_t(names) * 5 > bytes.size() - pos) return false;
        for (std::uint32_t i{}; i < names; ++i) string();
        const auto valid = [](std::uint32_t v, std::uint32_t count) { return v == None || v < count; };
        for (std::uint32_t i{}; i < directories; ++i) {
            const auto p = directory_at + std::size_t(i) * 16;
            if (!valid(Get<std::uint32_t>(bytes, p), names) ||
                !valid(Get<std::uint32_t>(bytes, p + 4), directories) ||
                !valid(Get<std::uint32_t>(bytes, p + 8), directories) ||
                !valid(Get<std::uint32_t>(bytes, p + 12), files)) return false;
        }
        for (std::uint32_t i{}; i < files; ++i) {
            const auto p = file_at + std::size_t(i) * 12;
            if (Get<std::uint32_t>(bytes, p) >= names ||
                !valid(Get<std::uint32_t>(bytes, p + 4), files) || Get<std::uint32_t>(bytes, p + 8) >= chunk_count)
                return false;
        }
        return bytes.size() - pos < 16; // Only AES alignment padding may remain.
    } catch (const std::runtime_error&) { return false; }
}
void Verify(Container& c, const Key& key) {
    if (!c.index_size) { c.state = State::Available; return; }
    const auto size = c.pak ? (c.index_size + 15) & ~15ULL : c.index_size;
    auto bytes = Range(c.path, c.index_offset, size, c.file_size);
    Decrypt(bytes, key);
    const bool valid = c.pak ? Sha1(std::span(bytes).first(static_cast<std::size_t>(c.index_size))) == c.index_hash :
        DirectoryValid(bytes, c.entries);
    c.state = valid ? State::Verified : State::InvalidKey;
    c.error = valid ? "" : (c.pak ? "pak index SHA1 mismatch" : "IoStore directory validation failed");
}
std::string Quote(std::string_view text) {
    constexpr char hex[] = "0123456789abcdef";
    std::string out = "\"";
    for (const unsigned char ch : text) {
        if (ch == '"' || ch == '\\') { out += '\\'; out += char(ch); }
        else if (ch < 32) { out += "\\u00"; out += hex[ch >> 4]; out += hex[ch & 15]; }
        else out += char(ch);
    }
    return out + '"';
}
std::string Csv(std::string_view text) {
    std::string out = "\"";
    for (char ch : text) { if (ch == '"') out += '"'; out += ch; }
    return out + '"';
}
} // namespace

std::string PathText(const std::filesystem::path& path) {
    const auto value = path.u8string(); return {reinterpret_cast<const char*>(value.data()), value.size()};
}
std::string GuidText(const Guid& guid) {
    constexpr char hex[] = "0123456789ABCDEF"; std::string out;
    // Unreal FGuid is four little-endian uint32 values, not UUID byte order.
    for (std::size_t word{}; word < 4; ++word) for (int byte = 3; byte >= 0; --byte) {
        const auto ch = guid[word * 4 + byte]; out += hex[ch >> 4]; out += hex[ch & 15];
    }
    return out;
}
std::string KeyText(const Key& key) {
    constexpr char hex[] = "0123456789ABCDEF"; std::string out = "0x";
    for (auto ch : key) { out += hex[ch >> 4]; out += hex[ch & 15]; } return out;
}
const char* StateId(State state) noexcept {
    switch (state) {
    case State::Unencrypted: return "unencrypted";
    case State::Missing: return "missing_key";
    case State::Available: return "key_available_unverified";
    case State::Verified: return "verified";
    case State::InvalidKey: return "key_validation_failed";
    default: return "read_or_format_error";
    }
}
Catalog Discover(const std::filesystem::path& root, const std::atomic_bool& stopped) {
    Catalog result; std::error_code ec;
    std::filesystem::recursive_directory_iterator it(root, ec), end;
    if (ec) result.scan_errors.push_back(PathText(root) + ": " + ec.message());
    while (it != end && !stopped.load()) {
        const auto path = it->path();
        const auto attributes = GetFileAttributesW(path.c_str());
        if (attributes != INVALID_FILE_ATTRIBUTES && (attributes & FILE_ATTRIBUTE_REPARSE_POINT)) {
            it.disable_recursion_pending();
            result.scan_errors.push_back(PathText(path) + ": reparse point excluded");
        } else {
            auto ext = path.extension().wstring();
            std::transform(ext.begin(), ext.end(), ext.begin(), ::towlower);
            if (ext == L".pak" || ext == L".utoc") {
                try { result.containers.push_back(Inspect(path)); }
                catch (const std::exception& e) { Container c; c.path = path; c.error = e.what(); result.containers.push_back(std::move(c)); }
            }
        }
        it.increment(ec);
        if (ec) { result.scan_errors.push_back(PathText(path) + ": " + ec.message()); ec.clear(); }
    }
    return result;
}
bool Collect(Catalog& catalog, KeyMap& keys, const std::function<bool(const Guid&, Key&)>& query,
             const std::atomic_bool& stopped) {
    std::set<Guid> requested, changed;
    for (const auto& c : catalog.containers) {
        if (stopped.load()) return !changed.empty();
        if (!c.encrypted || c.state == State::Error || c.state == State::Verified || !requested.insert(c.guid).second) continue;
        Key key{};
        if (query(c.guid, key)) {
            const auto previous = keys.find(c.guid);
            if (previous == keys.end() || previous->second != key) {
                keys[c.guid] = key; changed.insert(c.guid);
            }
        }
    }
    for (auto& c : catalog.containers) {
        if (stopped.load()) return !changed.empty();
        if (c.encrypted && c.state != State::Error && changed.contains(c.guid)) {
            c.state = State::Missing; c.error.clear();
        }
        if (!c.encrypted || c.state == State::Error || c.state == State::Verified) continue;
        const auto found = keys.find(c.guid);
        if (found == keys.end()) { c.state = State::Missing; continue; }
        if (c.state == State::Available || c.state == State::InvalidKey) continue;
        try { Verify(c, found->second); }
        catch (const std::exception& e) { c.state = State::Error; c.error = e.what(); }
    }
    return !changed.empty();
}
Counts Summarize(const Catalog& catalog, const KeyMap& keys) {
    Counts c; c.keys = keys.size(); std::set<Key> unique; std::set<Guid> missing_guids;
    for (const auto& [guid, key] : keys) unique.insert(key);
    c.unique_keys = unique.size(); c.errors = catalog.scan_errors.size();
    for (const auto& item : catalog.containers) {
        switch (item.state) {
        case State::Verified: ++c.verified; break;
        case State::Missing: ++c.missing; missing_guids.insert(item.guid); break;
        case State::Available: ++c.available; break;
        case State::InvalidKey: ++c.invalid; break;
        case State::Unencrypted: ++c.plain; break;
        default: ++c.errors; break;
        }
    }
    c.missing_guids = missing_guids.size();
    c.complete = !catalog.containers.empty() && !c.missing && !c.errors && !c.invalid && !c.available;
    return c;
}
std::string KeysJson(const KeyMap& keys) {
    std::string out = "{\n"; bool first = true;
    for (const auto& [guid, key] : keys) {
        if (!first) out += ",\n"; first = false;
        out += "  " + Quote(GuidText(guid)) + ": " + Quote(KeyText(key));
    }
    return out + "\n}\n";
}
std::string ReportJson(const Catalog& catalog, const KeyMap& keys,
                       const std::filesystem::path& root, std::string_view provider_error) {
    const auto c = Summarize(catalog, keys);
    SYSTEMTIME utc{}; GetSystemTime(&utc); char timestamp[32]{};
    std::snprintf(timestamp, sizeof(timestamp), "%04u-%02u-%02uT%02u:%02u:%02uZ",
        utc.wYear, utc.wMonth, utc.wDay, utc.wHour, utc.wMinute, utc.wSecond);
    std::string out = "{\n\"schemaVersion\":1,\"game\":\"sp\",\"pid\":" + std::to_string(GetCurrentProcessId()) +
        ",\"capturedAtUtc\":" + Quote(timestamp) + ",\"keySource\":\"engine_registry_and_previous_export\",\"root\":" + Quote(PathText(root)) +
        ",\"providerError\":" + Quote(provider_error) + ",\"complete\":" + (c.complete ? "true" : "false") +
        ",\"keyGuidCount\":" + std::to_string(c.keys) + ",\"uniqueKeyCount\":" + std::to_string(c.unique_keys) +
        ",\"verifiedPackages\":" + std::to_string(c.verified) + ",\"missingKeyPackages\":" + std::to_string(c.missing) +
        ",\"missingKeyGuidCount\":" + std::to_string(c.missing_guids) +
        ",\"unverifiedPackages\":" + std::to_string(c.available) + ",\"invalidKeyPackages\":" + std::to_string(c.invalid) +
        ",\"errorCount\":" + std::to_string(c.errors) + ",\"scanErrors\":[";
    bool first = true;
    for (const auto& error : catalog.scan_errors) { if (!first) out += ','; first = false; out += Quote(error); }
    out += "],\"packages\":[\n"; first = true;
    for (const auto& p : catalog.containers) {
        if (!first) out += ",\n"; first = false;
        out += "{\"path\":" + Quote(PathText(p.path.lexically_relative(root))) +
            ",\"status\":" + Quote(StateId(p.state)) + ",\"encrypted\":" + (p.encrypted ? "true" : "false") +
            ",\"guid\":" + Quote(p.encrypted ? GuidText(p.guid) : "") + ",\"error\":" + Quote(p.error) + '}';
    }
    return out + "\n]}\n";
}
std::string MissingCsv(const Catalog& catalog) {
    std::string out = "path,guid,status,detail\r\n";
    for (const auto& p : catalog.containers) if (p.state == State::Missing)
        out += Csv(PathText(p.path)) + ',' + Csv(GuidText(p.guid)) + ",missing_key,\"\"\r\n";
    return out;
}
} // namespace aes_keys
