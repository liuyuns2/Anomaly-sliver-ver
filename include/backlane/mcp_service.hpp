#pragma once
#include "backlane/plugin_scope.hpp"
#include "backlane/sdk/services/mcp.h"
#include <functional>
#include <memory>
#include <string>
#include <string_view>

namespace backlane {
class McpService final {
public:
    using Dispatcher = std::function<bool(const std::shared_ptr<PluginScope>&,std::uint32_t,std::function<void()>)>;
    using Callback = std::function<void(BacklaneGenerationHandleV1,std::string_view)>;
    explicit McpService(Dispatcher dispatcher);
    ~McpService();
    McpService(const McpService&) = delete;
    McpService& operator=(const McpService&) = delete;
    [[nodiscard]] bool Start() noexcept;
    void Stop() noexcept;
    [[nodiscard]] BacklaneStatusV1 Register(const std::shared_ptr<PluginScope>& scope,const BacklaneMcpToolSpecV1& spec,Callback callback,BacklaneGenerationHandleV1* handle);
    [[nodiscard]] BacklaneStatusV1 Release(const std::shared_ptr<PluginScope>& scope,BacklaneGenerationHandleV1 handle);
    [[nodiscard]] BacklaneStatusV1 Complete(const std::shared_ptr<PluginScope>& scope,BacklaneGenerationHandleV1 request,std::string_view result_json);
    [[nodiscard]] BacklaneStatusV1 RequestActive(const std::shared_ptr<PluginScope>& scope,BacklaneGenerationHandleV1 request,std::int32_t* active) const;
    [[nodiscard]] std::size_t ToolCount() const;
    [[nodiscard]] std::string Endpoint() const;
private:
    class Impl;
    std::shared_ptr<Impl> impl_;
};
}
