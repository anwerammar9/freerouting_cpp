#pragma once

#include <string>

namespace freerouting::core {

/** Java UUID.randomUUID().toString(): a version 4 UUID, "xxxxxxxx-xxxx-4xxx-[89ab]xxx-xxxxxxxxxxxx" (lower case). */
std::string random_uuid();

/** Java uuid.toString().substring(0, 6).toUpperCase() (RoutingJob.shortName, uuidToShortCode). */
std::string uuid_short_code(const std::string& p_uuid);

} // namespace freerouting::core
