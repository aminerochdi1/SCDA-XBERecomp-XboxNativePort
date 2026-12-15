// Found ahead of the Windows SDK's windows.h in the UWP build (uwp/uwp.cmake): the real header, then stand-ins for
// the desktop-only calls the host makes, so the shared sources build for an app container unchanged.
#pragma once
#include_next <windows.h>
#include "uwp_win32.h"
