#pragma once

#include "protocol.h"

namespace bemfa {

enum class State { unconfigured, connecting, subscribing, online, rejected, offline };

void configure_service(const Settings& settings);
State service_state();

} // namespace bemfa