#include "saved_keys.hpp"
#include <charconv>
#include <cstring>
#include <stdexcept>

namespace aes_keys {
namespace {
using namespace backlane::sdk;
void Check(BacklaneStatusV1 status) {
    if (!Succeeded(status)) throw std::runtime_error("cannot read previous key export");
}
struct JsonHandle {
    const BacklaneJsonServiceV1* json;
    BacklaneGenerationHandleV1 handle{};
    ~JsonHandle() { if (handle.id) json->release(json->user, handle); }
};
unsigned Hex(std::string_view text) {
    unsigned result{};
    const auto parsed = std::from_chars(text.data(), text.data() + text.size(), result, 16);
    if (parsed.ec != std::errc{} || parsed.ptr != text.data() + text.size())
        throw std::runtime_error("invalid hexadecimal value in previous key export");
    return result;
}
}
KeyMap ReadSavedKeys(const BacklaneHostApiV1* host, const BacklaneStorageServiceV1* storage) {
    std::size_t size{};
    const auto status = storage->read(storage->user, StringView("aes-keys.json"), {nullptr, 0}, &size);
    if (status.code == BACKLANE_STATUS_V1_NOT_FOUND) return {};
    Check(status);
    if (!size || size > 16 * 1024 * 1024) throw std::runtime_error("previous key export exceeds storage limits");
    std::string document(size, '\0');
    Check(storage->read(storage->user, StringView("aes-keys.json"),
        {reinterpret_cast<std::uint8_t*>(document.data()), document.size()}, &size));
    document.resize(size);
    const auto service = Host(host).Query<BacklaneJsonServiceV1>(BACKLANE_JSON_SERVICE_V1_ID);
    const auto* json = service.get();
    if (!json || json->struct_size < sizeof(*json) || !json->parse || !json->release || !json->kind ||
        !json->object_size || !json->object_key_at || !json->object_find || !json->string_value)
        throw std::runtime_error("JSON service unavailable for previous key export");
    JsonHandle root{json}; Check(json->parse(json->user, StringView(document), &root.handle));
    std::uint32_t kind{}; Check(json->kind(json->user, root.handle, &kind));
    if (kind != BACKLANE_JSON_V1_OBJECT) throw std::runtime_error("previous key export is not an object");
    std::size_t count{}; Check(json->object_size(json->user, root.handle, &count));
    KeyMap keys;
    for (std::size_t i{}; i < count; ++i) {
        std::array<char, 33> guid_text{}; size = guid_text.size();
        Check(json->object_key_at(json->user, root.handle, i, guid_text.data(), &size));
        if (size != guid_text.size()) throw std::runtime_error("previous key GUID must contain 32 hexadecimal digits");
        JsonHandle value{json}; Check(json->object_find(json->user, root.handle, {guid_text.data(), 32}, &value.handle));
        std::array<char, 67> key_text{}; size = key_text.size();
        Check(json->string_value(json->user, value.handle, key_text.data(), &size));
        if (size != key_text.size() || key_text[0] != '0' || key_text[1] != 'x')
            throw std::runtime_error("previous AES key must have a 0x prefix and 64 hexadecimal digits");
        Guid guid{}; Key key{};
        for (std::size_t word{}; word < 4; ++word) {
            const std::uint32_t number = Hex({guid_text.data() + word * 8, 8});
            std::memcpy(guid.data() + word * 4, &number, sizeof(number));
        }
        for (std::size_t byte{}; byte < key.size(); ++byte)
            key[byte] = static_cast<std::uint8_t>(Hex({key_text.data() + 2 + byte * 2, 2}));
        keys.emplace(guid, key);
    }
    return keys;
}
}
