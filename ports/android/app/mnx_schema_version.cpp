// SPDX-License-Identifier: GPL-3.0-only
// Export-only equivalent of MNXDOM SchemaValidate.cpp's version accessors.
// The values are derived at configuration from the pinned vendored W3C schema.
#include <string>

namespace mnx {
const std::string& getMnxSchemaId()
{
    static const std::string id = PORT_MNX_SCHEMA_ID;
    return id;
}
int getMnxSchemaVersion()
{
    return PORT_MNX_SCHEMA_VERSION;
}
}
