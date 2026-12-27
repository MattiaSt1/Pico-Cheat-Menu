#pragma once
#include <nds/ndstypes.h>
#include "ParasiteDefinitions.h"
#include "keyRepeat.h"

// List of DNS servers of the status screen: the input state machine that chooses the server and edits the address of
// the custom one. The settings screen opens it (see settingsEditor.h). The digits of the address are edited like the
// numbers of the cheat search in the in-game menu (see menu/numberEditor.h). The status screen draws the list from its
// state (see dnsListView.h).

/// @brief State of the list, updated once per frame with \see Update. All fields are words, since the variables of the
///        arm9 part are in VRAM, which ignores 8-bit writes.
struct DnsEditor
{
    /// @brief The states. The underlying type is u32, since the ARM toolchain uses short enums, which would be stored
    ///        with 8-bit writes.
    enum State : u32
    {
        IDLE,       ///< The list is closed.
        LIST,       ///< A server is chosen.
        EDIT,       ///< The address of the custom server is edited.
        CLOSING     ///< The list closes once all buttons are released.
    };
    static_assert(sizeof(State) == sizeof(u32), "Editor state must support word writes to VRAM");

    static constexpr u32 NUMBER_COUNT = 4;
    static constexpr u32 DIGITS_PER_NUMBER = 3;
    static constexpr u32 DIGIT_COUNT = NUMBER_COUNT * DIGITS_PER_NUMBER;

    State state;
    u32* settings;              ///< The settings that the list changes (\see SETTING_DNS), once it was open.
    u32 cursor;                 ///< The server under the cursor.
    u32 numbers[NUMBER_COUNT];  ///< The address being edited.
    u32 position;               ///< The digit being edited.
    u32 invalid;                ///< Nonzero if the address was not accepted, until it changes.
    KeyRepeat keyRepeat;

    /// @brief Returns what the digit at \p position counts in its number: 100, 10 or 1.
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

    /// @brief Opens the list to change the given settings.
    void Open(u32* settings)
    {
        this->settings = settings;
        cursor = settings[SETTING_DNS];
        keyRepeat.timer = 0; // a direction may still be held from the previous screen
        state = LIST;
    }

    /// @brief Moves the cursor to a server, also from the address being edited, which stays as it was before.
    void MoveTo(u32 server)
    {
        cursor = server;
        invalid = 0;
        state = LIST;
    }

    /// @brief Advances the list by one frame.
    /// @param keys The buttons that are held (KEYINPUT bits, set when pressed).
    /// @param pressed The buttons that are held since this frame.
    void Update(u32 keys, u32 pressed)
    {
        u32 directions = keyRepeat.Update(keys, pressed);
        switch (state)
        {
            case IDLE:
                break;
            case LIST:
                if (pressed & CHEAT_MENU_KEY_B)
                    state = CLOSING;
                else if ((pressed & CHEAT_MENU_KEY_A) && cursor == DNS_SERVER_CUSTOM)
                    StartEditing(settings[SETTING_CUSTOM_DNS]);
                else if (pressed & CHEAT_MENU_KEY_A)
                {
                    settings[SETTING_DNS] = cursor;
                    state = CLOSING;
                }
                else if (directions & (CHEAT_MENU_KEY_UP | CHEAT_MENU_KEY_DOWN))
                {
                    const u32 move = directions & CHEAT_MENU_KEY_DOWN ? 1 : DNS_SERVER_COUNT - 1;
                    cursor = (cursor + move) % DNS_SERVER_COUNT;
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

    /// @brief Adds one to the digit being edited or subtracts one. Only digits are offered that an address can have
    ///        after the digits before them, for example 0-2 at the start of a number and 0-5 after a 2.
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
        // The digits after this one can be too high now.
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
        settings[SETTING_CUSTOM_DNS] = address;
        settings[SETTING_DNS] = DNS_SERVER_CUSTOM;
        state = CLOSING;
    }
};
