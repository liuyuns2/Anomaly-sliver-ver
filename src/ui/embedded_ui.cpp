#include "render/dx12/embedded_host_internal.hpp"

#include "backlane/host_ui_service.hpp"

namespace ue5mem::embedded {

const BacklaneUiServiceV1* EmbeddedUiServiceTable() noexcept {
    return backlane::HostUiServiceTable();
}

}  // namespace ue5mem::embedded
