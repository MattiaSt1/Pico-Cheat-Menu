#pragma once
#include "common.h"

/// @brief Reads \p size bytes at \p offset. Returns false on an error or if the file is too short.
static inline bool file_readAt(FIL* file, u32 offset, void* buffer, u32 size)
{
    UINT bytesRead;
    return f_lseek(file, offset) == FR_OK && f_read(file, buffer, size, &bytesRead) == FR_OK && bytesRead == size;
}

/// @brief Replaces the content of the given small file, which is created if it is missing. The file is overwritten in
///        place and only then cut to size, so that a failed write leaves the previous content instead of an empty file.
///        Returns false on an error.
static inline bool file_replace(const char* path, const void* data, u32 size)
{
    FIL file;
    if (f_open(&file, path, FA_OPEN_ALWAYS | FA_WRITE) != FR_OK)
        return false;
    UINT written;
    bool saved = f_write(&file, data, size, &written) == FR_OK && written == size && f_truncate(&file) == FR_OK;
    return f_close(&file) == FR_OK && saved;
}
