#pragma once

// app0: is the installed package, which is read-only. ux0:data survives a new version of the app.
#ifdef __vita__
#define GODFIELD_ASSETS "app0:assets/"
#define GODFIELD_DATA "ux0:data/godfield-vita/"
#else
#define GODFIELD_ASSETS "assets/"
#define GODFIELD_DATA "build/host-data/"
#endif
