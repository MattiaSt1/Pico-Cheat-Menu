#pragma once
#include <nds/ndstypes.h>
#include "ParasiteDefinitions.h"
#include "dnsEditor.h"
#include "keyRepeat.h"

// The settings screen of the status screen: the input state machine that changes the settings (see settings.h). R opens
// it, and holding R there restores the default settings. The DNS server can also be chosen in a list, which opens in
// front of the settings (see dnsEditor.h). When the settings close, the arm7 part applies and saves what changed. The
// status screen draws them from the state (see settingsView.h).

/// @brief State of the settings screen, updated once per frame with \see Update. All fields are words, since the
///        variables of the arm9 part are in VRAM, which ignores 8-bit writes.
struct SettingsEditor
{
    /// @brief The states. The underlying type is u32, since the ARM toolchain uses short enums, which would be stored
    ///        with 8-bit writes.
    enum State : u32
    {
        IDLE,       ///< The settings are closed.
        LIST,       ///< The settings are changed.
        SAVING,     ///< The arm7 part applies and saves the settings.
        CLOSING     ///< The settings close once all buttons are released.
    };
    static_assert(sizeof(State) == sizeof(u32), "Editor state must support word writes to VRAM");

    /// @brief Frames that R is held before the time until the reset is shown. Releasing it earlier closes the settings.
    static constexpr u32 PRESS_FRAMES = 30;

    /// @brief Frames that R must be held alone to restore the default settings.
    static constexpr u32 RESET_HOLD_FRAMES = 180;

    State state;
    u32 cursor;                 ///< The setting under the cursor.
    u32 values[SETTING_COUNT];  ///< The settings being edited.
    u32 requested;              ///< Nonzero once the settings were asked for; they open as soon as they can.
    u32 failed;                 ///< Nonzero if the settings were not saved, until one changes or they are saved again.
    u32 resetFrames;            ///< Frames that R has been held alone since the settings opened.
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

    /// @brief Returns how many values a setting has.
    static u32 GetValueCount(u32 setting)
    {
        return setting == SETTING_DNS ? DNS_SERVER_COUNT : (setting == SETTING_CPU_BOOST ? 3 : 2);
    }

    /// @brief Moves the cursor to a setting and changes it to its next or its previous value.
    void Change(u32 setting, bool next)
    {
        const u32 count = GetValueCount(setting);
        cursor = setting;
        values[setting] = (values[setting] + (next ? 1 : count - 1)) % count;
        failed = 0;
    }

    /// @brief Moves the cursor to a setting and does what A does there: the DNS server is chosen in its list, any other
    ///        setting changes to its next value.
    void Use(u32 setting, DnsEditor& dnsEditor)
    {
        if (setting != SETTING_DNS)
        {
            Change(setting, true);
            return;
        }
        cursor = setting;
        dnsEditor.Open(values);
    }

    /// @brief Advances the settings screen by one frame. Must not be called while the list of DNS servers is open.
    /// @param keys The buttons that are held (KEYINPUT bits, set when pressed).
    /// @param pressed The buttons that are held since this frame.
    /// @param canOpen Whether the settings can open.
    /// @param box The mailbox, with the settings.
    /// @param dnsEditor The list of DNS servers.
    void Update(u32 keys, u32 pressed, bool canOpen, parasite_mailbox_t* box, DnsEditor& dnsEditor)
    {
        u32 repeated = keyRepeat.Update(keys, pressed, KeyRepeat::KEY_DIRECTIONS | CHEAT_MENU_KEY_A);
        switch (state)
        {
            case IDLE:
                if (requested && canOpen)
                    Open(box);
                break;
            case LIST:
            {
                const bool clickedR = keys == 0 && resetFrames != 0 && !IsResetting();
                UpdateReset(keys, pressed);
                if ((pressed & CHEAT_MENU_KEY_B) || clickedR)
                    Close(box);
                else if ((cursor == SETTING_DNS ? pressed : repeated) & CHEAT_MENU_KEY_A)
                    Use(cursor, dnsEditor);
                else if (repeated & CHEAT_MENU_KEY_RIGHT)
                    Change(cursor, true);
                else if (repeated & CHEAT_MENU_KEY_LEFT)
                    Change(cursor, false);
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
                    // The settings apply to this start, so there is nothing left to save if they close now.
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
    /// @brief Restores the default settings once R was held long enough. They are saved like any other change.
    void UpdateReset(u32 keys, u32 pressed)
    {
        if (keys != CHEAT_MENU_KEY_R || (resetFrames == 0 && !pressed))
            resetFrames = 0;
        else if (resetFrames < RESET_HOLD_FRAMES && ++resetFrames == RESET_HOLD_FRAMES)
        {
            for (u32 i = 0; i < SETTING_COUNT; i++)
                values[i] = 0; // the default of every setting
            failed = 0;
        }
    }

    void Open(const parasite_mailbox_t* box)
    {
        for (u32 i = 0; i < SETTING_COUNT; i++)
            values[i] = box->settings[i];
        cursor = 0;
        requested = 0;
        failed = 0;
        resetFrames = 0;
        keyRepeat.timer = 0; // A may still be held from opening the settings
        state = LIST;
    }

    /// @brief Closes the settings, after they are saved if something changed.
    void Close(parasite_mailbox_t* box)
    {
        bool changed = false;
        for (u32 i = 0; i < SETTING_COUNT; i++)
        {
            changed |= values[i] != box->settings[i];
            box->requestedSettings[i] = values[i];
        }
        if (changed)
            box->settingsStatus = PARASITE_SAVE_REQUESTED;
        failed = 0;
        resetFrames = 0;
        state = changed ? SAVING : CLOSING;
    }
};
