#pragma once

#include "backlane/service_graph.hpp"

#include <string>

namespace backlane {

[[nodiscard]] std::string SerializeServiceGraphSnapshotJson(
    const ServiceGraphSnapshot& snapshot);

}  // namespace backlane
