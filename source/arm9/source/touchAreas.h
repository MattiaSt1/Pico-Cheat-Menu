#pragma once
#include <nds/ndstypes.h>

// The parts of the bottom screen that can be touched. The status screen adds them while it draws the screen. All fields
// are words, since the variables of the ARM9 part are in VRAM, which ignores 8-bit writes.

/// @brief The action of touching an area. The first actions happen when the pen goes down, the ones from TOUCH_SET_MODE
///        on when the pen is lifted from the area. Two areas of a screen never have the same action and value. The
///        underlying type is u32, since the ARM toolchain uses short enums, which would be stored with 8-bit writes.
enum TouchAction : u32
{
    TOUCH_NONE,
    TOUCH_HOLD_RESET,       ///< Holds the button that resets the settings as long as the pen is down.
    TOUCH_DNS_DIGIT,        ///< Selects the digit in TouchArea::value, or changes it if it is selected.
    TOUCH_SET_MODE,         ///< The game starts in DS mode if TouchArea::value is 1.
    TOUCH_CHANGE_MODE,      ///< Changes to the other mode.
    TOUCH_OPEN_EDITOR,      ///< Opens the hotkey editor.
    TOUCH_START,            ///< Starts the game.
    TOUCH_PAUSE,            ///< Stops the countdown or lets it continue.
    TOUCH_LIST_ENTRY,       ///< Chooses the value in TouchArea::value in the list of a setting.
    TOUCH_OPEN_SETTINGS,    ///< Opens the settings.
    TOUCH_START_LAUNCHER,   ///< Returns to Pico Launcher.
    TOUCH_OPEN_LIST,        ///< Opens the list of the setting in TouchArea::value.
    TOUCH_SETTING_NEXT,     ///< Changes the setting in TouchArea::value to its next value.
    TOUCH_SETTING_PREVIOUS, ///< Changes the setting in TouchArea::value to its previous value.
    TOUCH_SETTINGS_TAB,     ///< Opens the tab of the settings with those of the game if TouchArea::value is 1.
    TOUCH_EDITOR_SAVE,      ///< Saves the combination in the hotkey editor.
    TOUCH_EDITOR_EXIT,      ///< Closes the hotkey editor.
    TOUCH_EDITOR_RESET      ///< Restores the default combination and closes the hotkey editor.
};
static_assert(sizeof(TouchAction) == sizeof(u32), "Touch actions must support word writes to VRAM");

/// @brief A part of the bottom screen that can be touched, and its action. The right and the bottom edge are exclusive.
struct TouchArea
{
    u32 left;
    u32 top;
    u32 right;
    u32 bottom;
    TouchAction action;
    u32 value;
};

/// @brief The areas of the bottom screen. If areas overlap, the one that was added first is used.
struct TouchAreas
{
    static constexpr u32 MAXIMUM_COUNT = 32;

    TouchArea areas[MAXIMUM_COUNT];
    u32 count;

    void Clear()
    {
        count = 0;
    }

    /// @brief Adds an area. Areas beyond the maximum count are ignored.
    void Add(u32 left, u32 top, u32 right, u32 bottom, TouchAction action, u32 value = 0)
    {
        if (count < MAXIMUM_COUNT)
            areas[count++] = { left, top, right, bottom, action, value };
    }

    /// @brief Returns the area at the given position, or \c nullptr if there is none.
    const TouchArea* Find(u32 x, u32 y) const
    {
        for (u32 i = 0; i < count; i++)
        {
            const TouchArea& area = areas[i];
            if (x >= area.left && x < area.right && y >= area.top && y < area.bottom)
                return &area;
        }
        return nullptr;
    }
};
