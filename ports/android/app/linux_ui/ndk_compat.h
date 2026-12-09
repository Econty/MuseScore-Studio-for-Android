// SPDX-License-Identifier: GPL-3.0-only
#pragma once

// The host runner uses NDK declarations and supplies the few platform entry points it calls.
#define __BIONIC_AVAILABILITY_GUARD(api) 1
#define __INTRODUCED_IN(...)
#define __INTRODUCED_IN_32(...)
#define __INTRODUCED_IN_64(...)
#define __DEPRECATED_IN(...)
#define __REMOVED_IN(...)
#define _Nullable
#define _Nonnull
#define _Null_unspecified
