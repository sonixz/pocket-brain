// Host shim: the firmware gets ArduinoJson 7.4.2 from PlatformIO (lib_deps);
// host builds use this pinned single header (MIT, see LICENSE.txt).
// GCC 13 reports false-positive -Wmaybe-uninitialized and -Wnull-dereference inside ArduinoJson's
// collection iterator after inlining; it is silenced for this library only.
#pragma once
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wmaybe-uninitialized"
#pragma GCC diagnostic ignored "-Wnull-dereference"
#endif
#include "ArduinoJson-v7.4.2.h"
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC diagnostic pop
#endif
