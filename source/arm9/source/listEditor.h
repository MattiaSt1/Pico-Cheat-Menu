#pragma once
#include <nds/ndstypes.h>
#include "ParasiteDefinitions.h"
#include "keyRepeat.h"
#include "settingOptions.h"

// List of the values of a setting: the input state machine that chooses a value and edits the address of the custom DNS
// server. The settings screen opens it (see settingsEditor.h). The digits of the address are edited like the numbers of
// the cheat search in the in-game menu (see menu/numberEditor.h). The status screen draws the list from its state (see
// listView.h).

/// @brief State of the list, updated once per frame with \see Update. All fields are words, since the variables of the
///        ARM9 part are in VRAM, which ignores 8-bit writes.
struct ListEditor
{
    /// @brief The states. The underlying type is u32, since the ARM toolchain uses short enums, which would be stored
    ///        with 8-bit writes.
    enum State : u32
    {
        IDLE,       ///< The list is closed.
        LIST,       ///< A value is chosen.
        EDIT,       ///< The address of the custom server is edited.
        CLOSING     ///< The list closes once all buttons are released.
    };
    static_assert(sizeof(State) == sizeof(u32), "Editor state must support word writes to VRAM");

    static constexpr u32 NUMBER_COUNT = 4;
    static constexpr u32 DIGITS_PER_NUMBER = 3;
    static constexpr u32 DIGIT_COUNT = NUMBER_COUNT * DIGITS_PER_NUMBER;

    State state;
    u32* slots;                 ///< The stored settings (\see SETTING_SLOT_COUNT), once the list was open.
    u32 setting;                ///< The setting that the list changes.
    u32 forGame;                ///< Nonzero if it changes the setting of the game instead of the one for all games.
    u32 cursor;                 ///< The value under the cursor, as it is stored.
    u32 numbers[NUMBER_COUNT];  ///< The address being edited.
    u32 position;               ///< The digit being edited.
    u32 invalid;                ///< Nonzero if the address was not accepted, until it changes.
    KeyRepeat keyRepeat;

    /// @brief Returns the place value of the digit at \p position in its number: 100, 10 or 1.
    static u32 GetDigitUnit(u32 position)
    {
        static const u32 sUnits[DIGITS_PER_NUMBER] = { 100, 10, 1 };
        return sUnits[position % DIGITS_PER_NUMBER];
    }

    /// @brief Returns the digit at \p position of the address being edited.
    u32 GetDigit(u32 position) const
    {
        return numbers[position / DIGITS_PER_NUMBER] / GetDigitUnit(position) % 10;
    }

    /// @brief Returns where the setting is stored.
    u32& GetSlot() const
    {
        return slots[setting_getSlot(setting, forGame)];
    }

    /// @brief Returns whether a stored value is the DNS server with an address that can be edited.
    bool IsCustomServer(u32 value) const
    {
        return setting == SETTING_DNS && value == (forGame ? DNS_SERVER_CUSTOM + 1 : DNS_SERVER_CUSTOM);
    }

    /// @brief Opens the list to change a setting in the given stored settings.
    void Open(u32* slots, u32 setting, bool forGame)
    {
        this->slots = slots;
        this->setting = setting;
        this->forGame = forGame;
        cursor = GetSlot();
        keyRepeat.timer = 0; // a direction may still be held from the previous screen
        state = LIST;
    }

    /// @brief Moves the cursor to a value. If the address is being edited, its changes are discarded.
    void MoveTo(u32 value)
    {
        cursor = value;
        invalid = 0;
        state = LIST;
    }

    /// @brief Advances the list by one frame.
    /// @param keys The buttons that are held (KEYINPUT bits, set when pressed).
    /// @param pressed The buttons that are held since this frame.
    /// @param box The mailbox, with the languages of the game.
    void Update(u32 keys, u32 pressed, const parasite_mailbox_t* box)
    {
        u32 directions = keyRepeat.Update(keys, pressed);
        switch (state)
        {
            case IDLE:
                break;
            case LIST:
                if (pressed & CHEAT_MENU_KEY_B)
                    state = CLOSING;
                else if ((pressed & CHEAT_MENU_KEY_A) && IsCustomServer(cursor))
                    StartEditing(slots[SETTING_CUSTOM_DNS]);
                else if (pressed & CHEAT_MENU_KEY_A)
                {
                    GetSlot() = cursor;
                    state = CLOSING;
                }
                else if (directions & (CHEAT_MENU_KEY_UP | CHEAT_MENU_KEY_DOWN))
                {
                    cursor = SettingOptions(box, setting, forGame, GetSlot()).GetNext(cursor,
                        directions & CHEAT_MENU_KEY_DOWN);
                }
                break;
            case EDIT:
                if (pressed & CHEAT_MENU_KEY_B)
                {
                    invalid = 0;
                    state = LIST;
                }
                else if (pressed & CHEAT_MENU_KEY_A)
                    Confirm();
                else if (directions)
                    Edit(directions);
                break;
            case CLOSING:
                if (keys == 0)
                    state = IDLE;
                break;
        }
    }

private:
    void StartEditing(u32 address)
    {
        for (u32 i = 0; i < NUMBER_COUNT; i++)
            numbers[i] = (address >> (8 * i)) & 0xFF;
        position = 0;
        invalid = 0;
        state = EDIT;
    }

    void Edit(u32 directions)
    {
        if ((directions & CHEAT_MENU_KEY_LEFT) && position > 0)
            position--;
        else if ((directions & CHEAT_MENU_KEY_RIGHT) && position + 1 < DIGIT_COUNT)
            position++;
        else if (directions & (CHEAT_MENU_KEY_UP | CHEAT_MENU_KEY_DOWN))
            ChangeDigit(directions & CHEAT_MENU_KEY_UP);
    }

    /// @brief Adds one to the digit being edited or subtracts one. Only digits that are valid after the preceding ones
    ///        are offered, for example 0-2 at the start of a number and 0-5 after a 2.
    void ChangeDigit(bool up)
    {
        u32 index = position / DIGITS_PER_NUMBER;
        u32 maximum = index == 0 ? 223 : 255; // the addresses after 223.255.255.255 are not for servers
        u32 unit = GetDigitUnit(position);
        u32 digit = GetDigit(position);
        u32 highest = (maximum - numbers[index] / (10 * unit) * (10 * unit)) / unit;
        if (highest > 9)
            highest = 9;
        u32 newDigit = up ? (digit >= highest ? 0 : digit + 1) : (digit == 0 ? highest : digit - 1);
        u32 number = numbers[index] - digit * unit + newDigit * unit;
        // The digits after this one may exceed the limit now.
        numbers[index] = number > maximum ? maximum : number;
        invalid = 0;
    }

    void Confirm()
    {
        u32 address = 0;
        for (u32 i = 0; i < NUMBER_COUNT; i++)
            address |= numbers[i] << (8 * i);
        if (!dnsServer_isValidAddress(address))
        {
            invalid = 1;
            return;
        }
        slots[SETTING_CUSTOM_DNS] = address;
        GetSlot() = cursor;
        state = CLOSING;
    }
};
