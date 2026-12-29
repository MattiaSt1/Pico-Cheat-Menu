#pragma once
#include <nds/ndstypes.h>
#include "ParasiteDefinitions.h"

// The values that the settings screen offers for a setting, for all games or for the game that starts (see settings.h).

/// @brief The values of a setting in the order in which they are shown, as they are stored (\see SETTING_SLOT_COUNT).
struct SettingOptions
{
    static constexpr u32 MAXIMUM_COUNT = 1 + GAME_LANGUAGE_COUNT;
    static_assert(DNS_SERVER_COUNT <= GAME_LANGUAGE_COUNT);

    u32 values[MAXIMUM_COUNT];
    u32 count;

    /// @brief Finds the options of a setting. The language of the game only has those of the ROM, and the chosen one.
    /// @param forGame Whether the setting is that of the game that starts.
    /// @param current The stored value of the setting.
    SettingOptions(const parasite_mailbox_t* box, u32 setting, bool forGame, u32 current)
        : count(0)
    {
        if (forGame)
            values[count++] = SETTING_GAME_AUTO;
        const u32 languages = forGame && setting == SETTING_LANGUAGE ? box->gameLanguages : 0;
        for (u32 i = 0; i < GetValueCount(setting); i++)
        {
            const u32 value = forGame ? i + 1 : i;
            if (languages == 0 || i == GAME_LANGUAGE_CONSOLE || value == current || (languages & (1u << i)))
                values[count++] = value;
        }
    }

    /// @brief Returns the option after a value or before it, also from the last one to the first one.
    u32 GetNext(u32 value, bool next) const
    {
        u32 index = 0;
        while (index + 1 < count && values[index] != value)
            index++;
        return values[(index + (next ? 1 : count - 1)) % count];
    }

private:
    static u32 GetValueCount(u32 setting)
    {
        switch (setting)
        {
            case SETTING_LANGUAGE:  return GAME_LANGUAGE_COUNT;
            case SETTING_CPU:       return CPU_COUNT;
            case SETTING_DNS:       return DNS_SERVER_COUNT;
            default:                return 2;
        }
    }
};
