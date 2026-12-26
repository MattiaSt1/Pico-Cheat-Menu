#include "common.h"
#include "ParasiteDefinitions.h"
#include "LoaderMemory.h"

/// @brief The next free address after the mailbox, for \see loaderMemory_reserve.
static u32 sNextFree = PARASITE_MAILBOX_ADDRESS + sizeof(parasite_mailbox_t);

void* loaderMemory_reserve(u32 size)
{
    u32 address = loaderMemory_align32(sNextFree);
    if (size > PARASITE_MAILBOX_ADDRESS + PARASITE_MAILBOX_SIZE - address)
        return nullptr;
    sNextFree = address + size;
    return (void*)address;
}
