#ifndef SYSTEM_H
#define SYSTEM_H

#if defined(_WIN32)
#define IS_WINDOWS 1
#else
#define IS_WINDOWS 0
#endif

#if defined(__APPLE__)
#define IS_MAC 1
#else
#define IS_MAC 0
#endif

#endif
