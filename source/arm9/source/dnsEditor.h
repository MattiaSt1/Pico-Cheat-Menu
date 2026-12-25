#pragma once
#include <nds/ndstypes.h>
#include "ParasiteDefinitions.h"

// List of DNS servers of the status screen: the input state machine that chooses the server and edits the address of
// the custom one. Y opens it. The digits of the address are edited like the numbers of the cheat search in the in-game
// menu (see handleEditKeys in menu/cheatMenu.c). The status screen draws the list from its state.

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

    /// @brief Holding a direction repeats it after REPEAT_DELAY frames, then every REPEAT_RATE frames, as in the
    ///        in-game menu.
    static constexpr u32 REPEAT_DELAY = 20;
    static constexpr u32 REPEAT_RATE = 4;

    static constexpr u32 KEY_DIRECTIONS = CHEAT_MENU_KEY_UP | CHEAT_MENU_KEY_DOWN | CHEAT_MENU_KEY_LEFT |
        CHEAT_MENU_KEY_RIGHT;

    /// @brief Y in \see previousKeys, next to the KEYINPUT bits.
    static constexpr u32 KEY_Y = 1 << 16;

    State state;
    u32 cursor;                 ///< The server under the cursor.
    u32 numbers[NUMBER_COUNT];  ///< The address being edited. While editing, a number can be up to 999.
    u32 position;               ///< The digit being edited.
    u32 invalid;                ///< Nonzero if the address was not accepted, until it changes.
    u32 previousKeys;           ///< The buttons of the previous frame.
    u32 repeatTimer;            ///< Frames until the direction that is held repeats.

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

    /// @brief Advances the list by one frame.
    /// @param keys The buttons that are held (KEYINPUT bits, set when pressed).
    /// @param canOpen Whether Y opens the list.
    /// @param box The mailbox, with Y and the choice.
    void Update(u32 keys, bool canOpen, parasite_mailbox_t* box)
    {
        if (box->heldKeysXY & PARASITE_KEY_Y)
            keys |= KEY_Y;
        u32 pressed = keys & ~previousKeys;
        previousKeys = keys;
        u32 directions = GetRepeatedDirections(keys, pressed);
        switch (state)
        {
            case IDLE:
                if (canOpen && keys == KEY_Y && (pressed & KEY_Y))
                {
                    cursor = box->dnsServer;
                    state = LIST;
                }
                break;
            case LIST:
                if (pressed & (CHEAT_MENU_KEY_B | KEY_Y))
                    state = CLOSING;
                else if ((pressed & CHEAT_MENU_KEY_A) && cursor == DNS_SERVER_CUSTOM)
                    StartEditing(box->dnsCustomAddress);
                else if (pressed & CHEAT_MENU_KEY_A)
                {
                    box->dnsServer = cursor;
                    state = CLOSING;
                }
                else if (directions & CHEAT_MENU_KEY_UP)
                    cursor = cursor == 0 ? DNS_SERVER_COUNT - 1 : cursor - 1;
                else if (directions & CHEAT_MENU_KEY_DOWN)
                    cursor = cursor == DNS_SERVER_COUNT - 1 ? 0 : cursor + 1;
                break;
            case EDIT:
                if (pressed & CHEAT_MENU_KEY_B)
                {
                    invalid = 0;
                    state = LIST;
                }
                else if (pressed & CHEAT_MENU_KEY_A)
                    Confirm(box);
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
    u32 GetRepeatedDirections(u32 keys, u32 pressed)
    {
        if (pressed & KEY_DIRECTIONS)
        {
            repeatTimer = REPEAT_DELAY;
            return pressed & KEY_DIRECTIONS;
        }
        u32 held = keys & KEY_DIRECTIONS;
        if (held == 0 || repeatTimer == 0 || --repeatTimer != 0)
            return 0;
        repeatTimer = REPEAT_RATE;
        return held;
    }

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
        u32* number = &numbers[position / DIGITS_PER_NUMBER];
        u32 unit = GetDigitUnit(position);
        u32 digit = GetDigit(position);
        if ((directions & CHEAT_MENU_KEY_LEFT) && position > 0)
            position--;
        else if ((directions & CHEAT_MENU_KEY_RIGHT) && position + 1 < DIGIT_COUNT)
            position++;
        else if (directions & CHEAT_MENU_KEY_UP)
            *number = digit == 9 ? *number - 9 * unit : *number + unit;
        else if (directions & CHEAT_MENU_KEY_DOWN)
            *number = digit == 0 ? *number + 9 * unit : *number - unit;
        if (directions & (CHEAT_MENU_KEY_UP | CHEAT_MENU_KEY_DOWN))
            invalid = 0;
    }

    void Confirm(parasite_mailbox_t* box)
    {
        u32 address = 0;
        for (u32 i = 0; i < NUMBER_COUNT; i++)
        {
            if (numbers[i] > 255)
            {
                invalid = 1;
                return;
            }
            address |= numbers[i] << (8 * i);
        }
        if (!dnsServer_isValidAddress(address))
        {
            invalid = 1;
            return;
        }
        box->dnsCustomAddress = address;
        box->dnsServer = DNS_SERVER_CUSTOM;
        state = CLOSING;
    }
};
