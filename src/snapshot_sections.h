#ifndef SNAPSHOT_SECTIONS_H
#define SNAPSHOT_SECTIONS_H

/* puts the including file's globals in the sections a save captures, with GCC builds handled by CMake */
#if defined(_MSC_VER)
#pragma data_seg(".gdata$m")
#pragma bss_seg(".gbss$m")
#elif defined(__clang__) && defined(__APPLE__)
#pragma clang section data = "__DATA,gdata" bss = "__DATA,gbss"
#elif defined(__clang__) && defined(__linux__)
#pragma clang section data = "gdata" bss = "gbss"
#endif

#endif
