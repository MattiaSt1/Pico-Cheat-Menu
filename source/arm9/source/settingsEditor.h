#pragma once
#include <nds/ndstypes.h>
#include "ParasiteDefinitions.h"
#include "keyRepeat.h"
#include "dsMode.h"
#include "listEditor.h"
#include "settingOptions.h"

// The settings screen of the status screen: the input state machine that changes the settings (see settings.h). R opens
// it, and holding R there restores the default settings. It has two tabs: the settings of the game that starts, and
// those for all games. A opens a list with the values of a setting in front of the settings (see listEditor.h). When
// the settings close, the ARM7 part applies and saves what changed. The status screen draws them from the state (see
// settingsView.h).

/// @brief State of the settings screen, updated once per frame with \see Update. All fields are words, since the
///        variables of the ARM9 part are in VRAM, which ignores 8-bit writes.
struct SettingsEditor
{
    /// @brief The states. The underlying type is u32, since the ARM toolchain uses short enums, which would be stored
    ///        with 8-bit writes.
    enum State : u32
    {
        IDLE,       ///< The settings are closed.
        LIST,       ///< The settings are changed.
        SAVING,     ///< The ARM7 part applies and saves the settings.
        CLOSING     ///< The settings close once all buttons are released.
    };
    static_assert(sizeof(State) == sizeof(u32), "Editor state must support word writes to VRAM");

    /// @brief Frames that R is held before the time until the reset is shown. Releasing it earlier closes the settings.
    static constexpr u32 PRESS_FRAMES = 30;

    /// @brief Frames that R must be held alone to restore the default settings.
    static constexpr u32 RESET_HOLD_FRAMES = 180;

    State state;
    u32 cursor;                 ///< The setting under the cursor.
    u32 slots[SETTING_SLOT_COUNT]; ///< The stored settings being edited.
    u32 forGame;                ///< Nonzero if the tab with the settings of the game is open.
    u32 hasGame;                ///< Nonzero if the game can have settings of its own.
    u32 requested;              ///< Nonzero once the settings were requested; they open as soon as possible.
    u32 failed;                 ///< Nonzero if the settings were not saved, until one changes or they are saved again.
    u32 resetFrames;            ///< Frames that R has been held alone since the settings opened.
    u32 isDs;                   ///< Nonzero if the console is a DS, which has neither 134 MHz nor the Wi-Fi of a DSi.
    u32 gameInDsiMode;          ///< Nonzero if the game starts in DSi mode, where it has both by itself.
    u32 lock;                   ///< Why settings of the game have no effect (\see SETTINGS_LOCK_NONE).
    KeyRepeat keyRepeat;

    /// @brief Returns whether R is held to restore the default settings, and not only just pressed.
    bool IsResetting() const
    {
        return resetFrames > PRESS_FRAMES;
    }

    /// @brief Returns the whole seconds left until the default settings are restored, or 0 once they are.
    u32 ResetSeconds() const
    {
        return (RESET_HOLD_FRAMES - resetFrames + 59) / 60;
    }

    /// @brief Returns the stored value of a setting in the open tab.
    u32 GetSlot(u32 setting) const
    {
        return slots[setting_getSlot(setting, forGame)];
    }

    /// @brief Returns whether a setting cannot be changed in the open tab, since it does not apply. It keeps its value.
    bool IsLocked(u32 setting) const
    {
        if (IsForDsi(setting) && (isDs || (forGame && gameInDsiMode)))
            return true;
        const bool needsList = setting == SETTING_SOFT_RESET || setting == SETTING_LANGUAGE ||
            setting == SETTING_WIFI || setting == SETTING_DNS;
        return forGame && lock != SETTINGS_LOCK_NONE && needsList;
    }

    /// @brief Opens the settings with the values in the mailbox.
    void Open(const parasite_mailbox_t* box)
    {
        for (u32 i = 0; i < SETTING_SLOT_COUNT; i++)
            slots[i] = box->settingSlots[i];
        hasGame = parasite_hasGame(box);
        forGame = hasGame;
        cursor = 0;
        requested = 0;
        failed = 0;
        resetFrames = 0;
        isDs = !box->supportsCpuBoost;
        gameInDsiMode = dsMode_startsInDsiMode(box);
        UpdateLock(box);
        keyRepeat.timer = 0; // a direction may still be held from the previous screen
        state = LIST;
    }

    /// @brief Opens the tab with the settings of the game, if it can have any, or the one with those for all games.
    void OpenTab(bool game)
    {
        forGame = game && hasGame;
        resetFrames = 0;
    }

    /// @brief Moves the cursor to a setting and changes it to its next or its previous value, unless it is locked.
    void Change(const parasite_mailbox_t* box, u32 setting, bool next)
    {
        cursor = setting;
        if (IsLocked(setting))
            return;
        u32& slot = slots[setting_getSlot(setting, forGame)];
        slot = SettingOptions(box, setting, forGame, slot).GetNext(slot, next);
        failed = 0;
    }

    /// @brief Moves the cursor to a setting and opens the list of its values, unless it is locked.
    void OpenList(u32 setting, ListEditor& listEditor)
    {
        cursor = setting;
        if (!IsLocked(setting))
            listEditor.Open(slots, setting, forGame);
    }

    /// @brief Advances the settings screen by one frame. Must not be called while the list of a setting is open.
    /// @param keys The buttons that are held (KEYINPUT bits, set when pressed).
    /// @param pressed The buttons that are held since this frame.
    /// @param box The mailbox, with the settings.
    /// @param listEditor The list of the values of a setting.
    void Update(u32 keys, u32 pressed, parasite_mailbox_t* box, ListEditor& listEditor)
    {
        u32 repeated = keyRepeat.Update(keys, pressed);
        UpdateLock(box);
        switch (state)
        {
            case IDLE:
                break;
            case LIST:
            {
                const bool clickedR = keys == 0 && resetFrames != 0 && !IsResetting();
                UpdateReset(keys, pressed);
                if ((pressed & CHEAT_MENU_KEY_B) || clickedR)
                    Close(box);
                else if (pressed & CHEAT_MENU_KEY_SELECT)
                    OpenTab(!forGame);
                else if (pressed & CHEAT_MENU_KEY_A)
                    OpenList(cursor, listEditor);
                else if (repeated & CHEAT_MENU_KEY_RIGHT)
                    Change(box, cursor, true);
                else if (repeated & CHEAT_MENU_KEY_LEFT)
                    Change(box, cursor, false);
                else if (repeated & (CHEAT_MENU_KEY_UP | CHEAT_MENU_KEY_DOWN))
                {
                    const u32 move = repeated & CHEAT_MENU_KEY_DOWN ? 1 : SETTING_ROW_COUNT - 1;
                    cursor = (cursor + move) % SETTING_ROW_COUNT;
                }
                break;
            }
            case SAVING:
                if (box->settingsStatus == PARASITE_SAVE_DONE)
                    state = CLOSING;
                else if (box->settingsStatus == PARASITE_SAVE_FAILED)
                {
                    // The settings apply to this start, so closing them now requires no further save.
                    failed = 1;
                    state = LIST;
                }
                break;
            case CLOSING:
                if (keys == 0)
                    state = IDLE;
                break;
        }
    }

private:
    /// @brief Returns whether a setting is only for games in DS mode on a DSi.
    static bool IsForDsi(u32 setting)
    {
        return setting == SETTING_CPU || setting == SETTING_WIFI;
    }

    /// @brief Updates \see lock, since the ARM7 part may still be determining it when the settings open.
    void UpdateLock(const parasite_mailbox_t* box)
    {
        lock = box->loaderSupportsList ? box->settingsLock : SETTINGS_LOCK_LOADER_UNSUPPORTED;
    }

    /// @brief Restores the default settings of the open tab once R was held long enough. They are saved like any other
    ///        change. The game mode stays, since the settings screen does not show it, and so do those
    ///        that a DS cannot change.
    void UpdateReset(u32 keys, u32 pressed)
    {
        if (keys != CHEAT_MENU_KEY_R || (resetFrames == 0 && !pressed))
            resetFrames = 0;
        else if (resetFrames < RESET_HOLD_FRAMES && ++resetFrames == RESET_HOLD_FRAMES)
        {
            const u32 count = forGame ? SETTING_ROW_COUNT : SETTING_GAME_MODE;
            for (u32 i = 0; i < count; i++)
            {
                if (!IsForDsi(i) || !isDs)
                    slots[setting_getSlot(i, forGame)] = 0; // the default of every setting
            }
            failed = 0;
        }
    }

    /// @brief Closes the settings, after they are saved if something changed.
    void Close(parasite_mailbox_t* box)
    {
        bool changed = false;
        for (u32 i = 0; i < SETTING_SLOT_COUNT; i++)
        {
            changed |= slots[i] != box->settingSlots[i];
            box->requestedSlots[i] = slots[i];
        }
        if (changed)
            box->settingsStatus = PARASITE_SAVE_REQUESTED;
        failed = 0;
        resetFrames = 0;
        state = changed ? SAVING : CLOSING;
    }
};
