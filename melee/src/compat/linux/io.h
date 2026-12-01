// MSVC <io.h> subset used by the native tools.
#ifndef FREAK_MELEE_LINUX_IO_H
#define FREAK_MELEE_LINUX_IO_H

#define _O_TEXT 0x4000
#define _O_BINARY 0x8000

// POSIX streams have no text mode, so every descriptor is already binary.
static inline int _setmode(int fd, int mode)
{
    (void) fd;
    (void) mode;
    return _O_BINARY;
}

#endif
