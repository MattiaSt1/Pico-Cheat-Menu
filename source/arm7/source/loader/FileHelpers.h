#pragma once
#include "common.h"

/// @brief Reads \p size bytes at \p offset. Returns false on an error or if the file is too short.
static inline bool file_readAt(FIL* file, u32 offset, void* buffer, u32 size)
{
    UINT bytesRead;
    return f_lseek(file, offset) == FR_OK && f_read(file, buffer, size, &bytesRead) == FR_OK && bytesRead == size;
}
