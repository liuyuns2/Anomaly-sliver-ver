#include "catalog.hpp"
#include "native_keys.hpp"
#include "saved_keys.hpp"
#include <backlane/sdk/localization.hpp>
#include <windows.h>
#include <algorithm>
#include <chrono>
#include <memory>
#include <mutex>

namespace {
using namespace aes_keys;
using namespace backlane::sdk;
struct Row { std::string path, guid, error; State state; };
struct View {
    Counts counts;
    std::size_t packages{};
    std::vector<Row> rows;
    std::string provider_error, export_error;
    bool ready{}, exported{};
};
struct Context {
    const BacklaneHostApiV1* host{};
    const BacklaneSchedulerServiceV1* scheduler{};
    const BacklaneStorageServiceV1* storage{};
    Localizer localizer;
    int window_open{1}; // Render only; the host restores this flag when reopening.
    std::filesystem::path root;
    NativeKeys native;
    Catalog catalog;
    KeyMap keys;
    std::mutex view_mutex, task_mutex;
    View view;
    BacklaneGenerationHandleV1 task{};
    std::atomic_bool stopped{true}, refresh{}, export_requested{};
    bool initialized{}, dirty{};
    std::chrono::steady_clock::time_point next_discovery{};
};
void BACKLANE_CALL Poll(void*, BacklaneGenerationHandleV1);

bool Arm(Context& c, std::uint32_t delay) {
    std::scoped_lock lock(c.task_mutex);
    if (c.stopped.load()) return false;
    return Succeeded(c.scheduler->schedule(c.scheduler->user, delay, Poll, &c, &c.task));
}
BacklaneByteSpanV1 Bytes(std::string_view text) {
    return {reinterpret_cast<const std::uint8_t*>(text.data()), text.size()};
}
bool Write(Context& c, std::string_view name, const std::string& text) {
    return Succeeded(c.storage->write_atomic(c.storage->user, StringView(name), Bytes(text)));
}
bool Export(Context& c) {
    // The report is written last and contains the authoritative package statuses.
    const bool ok = Write(c, "aes-keys.json", KeysJson(c.keys)) &&
        Write(c, "missing-keys.csv", MissingCsv(c.catalog)) &&
        Write(c, "aes-report.json", ReportJson(c.catalog, c.keys, c.root, c.native.Error()));
    if (ok) c.dirty = false;
    return ok;
}
void Publish(Context& c, bool exported, std::string export_error) {
    View v; v.ready = true; v.exported = exported;
    v.counts = Summarize(c.catalog, c.keys); v.packages = c.catalog.containers.size();
    v.provider_error = c.native.Error(); v.export_error = std::move(export_error);
    // Show missing keys first, followed by invalid keys/metadata errors. The full
    // report retains every package, including successful and unencrypted ones.
    for (const auto& p : c.catalog.containers)
        if (p.state == State::Missing || p.state == State::InvalidKey || p.state == State::Error || p.state == State::Available)
            v.rows.push_back({PathText(p.path.lexically_relative(c.root)), p.encrypted ? GuidText(p.guid) : "", p.error, p.state});
    for (const auto& e : c.catalog.scan_errors) v.rows.push_back({e, "", "", State::Error});
    std::stable_sort(v.rows.begin(), v.rows.end(), [](const Row& a, const Row& b) {
        return (a.state == State::Missing) > (b.state == State::Missing);
    });
    std::scoped_lock lock(c.view_mutex); c.view = std::move(v);
}
void BACKLANE_CALL Poll(void* raw, BacklaneGenerationHandleV1) {
    auto& c = *static_cast<Context*>(raw);
    if (c.stopped.load()) return;
    try {
        const auto now = std::chrono::steady_clock::now();
        const bool refresh = c.refresh.exchange(false);
        if (!c.initialized || refresh) {
            const auto saved = ReadSavedKeys(c.host, c.storage);
            c.keys.insert(saved.begin(), saved.end());
            c.native.Load(c.host); c.initialized = true;
        }
        if (refresh || now >= c.next_discovery) {
            auto fresh = Discover(c.root, c.stopped);
            // Reuse validation only when a container and its index metadata have
            // not changed. Replacements, newly downloaded files and errors retry.
            std::map<std::filesystem::path, const Container*> previous;
            for (const auto& p : c.catalog.containers) previous.emplace(p.path, &p);
            for (auto& p : fresh.containers) if (const auto old = previous.find(p.path); old != previous.end()) {
                const auto& o = *old->second;
                if (p.state != State::Error && o.state != State::Error && p.file_size == o.file_size &&
                    p.modified == o.modified && p.guid == o.guid && p.index_offset == o.index_offset &&
                    p.index_size == o.index_size && p.index_hash == o.index_hash && p.encrypted == o.encrypted) {
                    p.state = o.state; p.error = o.error;
                }
            }
            c.catalog = std::move(fresh); c.dirty = true;
            c.next_discovery = now + std::chrono::seconds(30);
        }
        const bool collected = Collect(c.catalog, c.keys, [&](const Guid& g, Key& k) { return c.native.Query(g, k); }, c.stopped);
        c.dirty = c.dirty || collected;
        if (c.stopped.load()) return;
        bool exported{}; std::string error;
        const bool requested = c.export_requested.exchange(false);
        if (c.dirty || requested) {
            exported = Export(c);
            if (!exported) error = "atomic export failed; retained in memory, retry with Export";
        } else { std::scoped_lock lock(c.view_mutex); exported = c.view.exported; }
        Publish(c, exported, std::move(error));
    } catch (const std::exception& e) {
        std::scoped_lock lock(c.view_mutex); c.view.export_error = e.what();
    } catch (...) {
        std::scoped_lock lock(c.view_mutex); c.view.export_error = "collection callback failed";
    }
    if (!c.stopped.load() && !Arm(c, 1000)) {
        std::scoped_lock lock(c.view_mutex); c.view.export_error = "worker scheduling failed";
    }
}
template<class T> const T* Service(const Host& host, std::string_view id) {
    const auto service = host.Query<T>(id);
    return service && service->struct_size >= sizeof(T) ? service.get() : nullptr;
}
BacklaneStatusV1 BACKLANE_CALL Load(const BacklaneHostApiV1* host, void** out) {
    if (!out) return {BACKLANE_STATUS_V1_INVALID_ARGUMENT, 0, {}};
    *out = nullptr;
    try {
        auto c = std::make_unique<Context>(); c->host = host; c->localizer = Localizer(host);
        const Host api(host);
        c->scheduler = Service<BacklaneSchedulerServiceV1>(api, BACKLANE_SCHEDULER_SERVICE_V1_ID);
        c->storage = Service<BacklaneStorageServiceV1>(api, BACKLANE_STORAGE_SERVICE_V1_ID);
        if (!c->scheduler || !c->scheduler->schedule || !c->scheduler->cancel || !c->storage || !c->storage->write_atomic || !c->storage->read)
            return {BACKLANE_STATUS_V1_UNAVAILABLE, 0, {}};
        std::wstring path(32768, L'\0');
        const auto size = GetModuleFileNameW(nullptr, path.data(), static_cast<DWORD>(path.size()));
        if (!size || size >= path.size()) return {BACKLANE_STATUS_V1_FAILED, 0, {}};
        path.resize(size);
        const auto executable = std::filesystem::path(path);
        if (_wcsicmp(executable.filename().c_str(), L"SilverPalaceClient-Win64-Shipping.exe") == 0)
            c->root = executable.parent_path().parent_path().parent_path();
        // Offline test hosts still exercise lifecycle and unavailable-provider UI,
        // but never recursively scan their own executable directory.
        *out = c.release(); return Ok();
    } catch (...) { return {BACKLANE_STATUS_V1_FAILED, 0, {}}; }
}
BacklaneStatusV1 BACKLANE_CALL Start(void* raw) {
    auto& c = *static_cast<Context*>(raw);
    try {
        c.stopped.store(false);
        if (c.root.empty()) {
            std::scoped_lock lock(c.view_mutex);
            c.view.provider_error = "Silver Palace client module is unavailable"; c.view.ready = true;
            return Ok();
        }
        return Arm(c, 0) ? Ok() : BacklaneStatusV1{BACKLANE_STATUS_V1_FAILED, 0, {}};
    } catch (...) { return {BACKLANE_STATUS_V1_FAILED, 0, {}}; }
}
BacklaneStatusV1 BACKLANE_CALL Stop(void* raw, std::uint32_t) {
    auto& c = *static_cast<Context*>(raw); c.stopped.store(true);
    try {
        BacklaneGenerationHandleV1 task{};
        { std::scoped_lock lock(c.task_mutex); task = c.task; c.task = {}; }
        if (task.id) c.scheduler->cancel(c.scheduler->user, task);
        // Scope drains in-flight Worker callbacks before on_unload destroys data.
        return Ok();
    } catch (...) { return {BACKLANE_STATUS_V1_FAILED, 0, {}}; }
}
void BACKLANE_CALL Unload(void* raw) { try { delete static_cast<Context*>(raw); } catch (...) {} }
void Text(const BacklaneUiServiceV1* ui, const std::string& text) { ui->text(ui->user, StringView(text)); }
std::string LocalizedStatus(const Localizer& localizer, std::string_view key, std::string_view fallback,
                   std::initializer_list<std::string_view> args) {
    return localizer.Format(key, fallback, {args.begin(), args.size()});
}
std::string Status(const Localizer& localizer, State state) {
    switch (state) {
    case State::Missing: return localizer.Text("status.missing", "Missing key");
    case State::InvalidKey: return localizer.Text("status.invalid", "Key validation failed");
    case State::Available: return localizer.Text("status.unverified", "Key captured; no verifiable index");
    default: return localizer.Text("status.error", "Read or format error");
    }
}
void BACKLANE_CALL Draw(void* raw, const BacklaneUiServiceV1* ui) {
    try {
        auto& c = *static_cast<Context*>(raw);
        if (!ui || ui->service_version < 1 || ui->struct_size < offsetof(BacklaneUiServiceV1, button_enabled) + sizeof(ui->button_enabled) ||
            !ui->begin_window || !ui->end_window || !ui->text || !ui->button_enabled ||
            !ui->begin_child || !ui->end_child) return;
        const auto& localizer = c.localizer;
        UiWindow window(ui, localizer.Text("window.title", "AES Keys"), &c.window_open);
        if (!window) return;
        View v; { std::scoped_lock lock(c.view_mutex); v = c.view; }
        Text(ui, localizer.Text("label.scope", "Collects keys for local PAK/IoStore containers, including downloaded resources"));
        if (!v.ready) Text(ui, localizer.Text("status.collecting", "Collecting and validating resource indexes..."));
        Text(ui, LocalizedStatus(localizer, "label.summary", "Packages: {0} | Key GUIDs: {1} | Distinct keys: {2}",
            {std::to_string(v.packages), std::to_string(v.counts.keys), std::to_string(v.counts.unique_keys)}));
        Text(ui, LocalizedStatus(localizer, "label.coverage", "Verified: {0} | Missing key: {1} | Unencrypted: {2}",
            {std::to_string(v.counts.verified), std::to_string(v.counts.missing), std::to_string(v.counts.plain)}));
        Text(ui, LocalizedStatus(localizer, "label.missing_guids", "Missing key GUIDs: {0}", {std::to_string(v.counts.missing_guids)}));
        Text(ui, localizer.Text("label.remote_source", "Remote resource keys are supplied after account login, before role entry"));
        Text(ui, LocalizedStatus(localizer, "label.errors", "Unverified: {0} | Invalid key: {1} | Read/format/scan errors: {2}",
            {std::to_string(v.counts.available), std::to_string(v.counts.invalid), std::to_string(v.counts.errors)}));
        Text(ui, v.counts.complete ? localizer.Text("status.complete", "All discovered local containers verified or unencrypted") :
            localizer.Text("status.partial", "Capture incomplete; see unresolved packages below"));
        if (!v.provider_error.empty()) Text(ui, LocalizedStatus(localizer, "label.provider_error", "Key provider unavailable: {0}", {v.provider_error}));
        if (!v.export_error.empty()) Text(ui, LocalizedStatus(localizer, "label.export_error", "Export/collection error: {0}", {v.export_error}));
        if (ui->button_enabled(ui->user, StringView(localizer.Text("action.refresh", "Rescan resources and retry provider")), 0, 0, !c.root.empty()))
            c.refresh.store(true);
        if (ui->button_enabled(ui->user, StringView(localizer.Text("action.export", "Export keys and package report")), 0, 0, v.ready && !c.root.empty()))
            c.export_requested.store(true);
        Text(ui, localizer.Text("label.output", "Output: Backlane/state/plugins/backlane.aes-keys/"));
        Text(ui, localizer.Text("label.files", "aes-keys.json | aes-report.json | missing-keys.csv"));
        if (v.exported) Text(ui, localizer.Text("status.exported", "Export saved; updates automatically as keys are collected"));
        Text(ui, localizer.Text("label.polling", "Checks missing keys every second; rescans local resources every 30 seconds"));
        Text(ui, localizer.Text("label.unresolved", "Packages needing attention (missing keys first)"));
        const bool child = ui->begin_child(ui->user, StringView("aes-unresolved"), 0, 320, 0) != 0;
        if (child) for (const auto& row : v.rows) {
            Text(ui, LocalizedStatus(localizer, "label.package", "{0} | {1} | GUID: {2}", {row.path, Status(localizer, row.state), row.guid}));
            if (!row.error.empty()) Text(ui, LocalizedStatus(localizer, "label.detail", "Detail: {0}", {row.error}));
        }
        ui->end_child(ui->user);
    } catch (...) {}
}
} // namespace
BACKLANE_SDK_EXPORT BacklaneStatusV1 BACKLANE_CALL BacklanePluginEntryV1(BacklanePluginDescriptorV1* out) {
    if (!out || out->struct_size < sizeof(*out)) return {BACKLANE_STATUS_V1_INVALID_ARGUMENT, 0, {}};
    *out = {sizeof(*out), BACKLANE_PLUGIN_API_V1_MAJOR, BACKLANE_PLUGIN_API_V1_MINOR,
        StringView("backlane.aes-keys"), StringView("AES Keys"), StringView("Backlane"), StringView("1.0.0"),
        Load, Start, Stop, Unload, nullptr, Draw};
    return Ok();
}
