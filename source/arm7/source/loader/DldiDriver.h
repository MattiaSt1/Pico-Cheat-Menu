#pragma once
#include "dldiHeader.h"

/// @brief Class representing a DLDI driver.
class DldiDriver
{
    dldi_header_t* _driver;
public:
    explicit DldiDriver(dldi_header_t* driver)
        : _driver(driver) { }

    /// @brief Relocates the driver to its current ram address.
    void Relocate()
    {
        Relocate((u32)_driver);
    }

    /// @brief Relocates the driver to the given targetAddress.
    /// @param targetAddress The address to relocate the driver to.
    void Relocate(u32 targetAddress);

    /// @brief Clears the bss area of the driver if needed, making it ready for use.
    ///        This method should only be used after placing the driver in a memory region
    ///        with enough space and relocating it.
    void PrepareForUse();

    /// @brief Calls the startup function of the DLDI driver and returns the result.
    /// @return \c true if startup was successful, or \c false otherwise.
    bool Startup()
    {
        return ((dldi_startup_func_t)_driver->startupFuncAddress)();
    }

    /// @brief Reads sectors using this DLDI driver.
    /// @param sector The sector to start reading at.
    /// @param count The number of sectors to read.
    /// @param dst The destination buffer.
    /// @return \c true if reading was successful, or \c false otherwise.
    bool ReadSectors(u32 sector, u32 count, void* dst)
    {
        return ((dldi_read_func_t)_driver->readSectorsFuncAddress)(sector, count, dst);
    }

    /// @brief Writes sectors using this DLDI driver.
    /// @param sector The sector to start writing at.
    /// @param count The number of sectors to write.
    /// @param src The source buffer.
    /// @return \c true if writing was successful, or \c false otherwise.
    bool WriteSectors(u32 sector, u32 count, const void* src)
    {
        return ((dldi_write_func_t)_driver->writeSectorsFuncAddress)(sector, count, src);
    }
};
