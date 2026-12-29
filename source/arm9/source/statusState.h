#pragma once
#include <nds/ndstypes.h>
#include "ParasiteDefinitions.h"
#include "hotkeyEditor.h"
#include "listEditor.h"
#include "settingsEditor.h"
#include "touchAreas.h"

// The state that the parts of the status screen share. statusScreen.cpp changes it, the screens show it. All fields are
// words, since the variables of the ARM9 part are in VRAM, which ignores 8-bit writes.

/// @brief The options of the status screen, from the top to the bottom. Up and Down select one, and A uses it. Left and
///        Right move between OPTION_START or OPTION_SETTINGS and the one next to it.
enum
{
    OPTION_SETTINGS,
    OPTION_MODE,
    OPTION_HOTKEY,
    OPTION_START,
    OPTION_ROW_COUNT,
    OPTION_PAUSE = OPTION_ROW_COUNT, ///< At the left of OPTION_START.
    OPTION_LAUNCHER                  ///< At the left of OPTION_SETTINGS.
};

/// @brief A part of the bottom screen that the pen or a button presses. It is drawn in another color.
struct PressedArea
{
    TouchAction action; ///< TOUCH_NONE if nothing is pressed.
    u32 value;
    u32 frames;         ///< Frames since it was pressed.
};

// The editors on the bottom screen. Only one of them is open at a time, except that the list of a setting opens in
// front of the settings.
extern HotkeyEditor gHotkeyEditor;
extern ListEditor gListEditor;
extern SettingsEditor gSettingsEditor;

/// @brief The selected option (\see OPTION_SETTINGS).
extern u32 gOption;

/// @brief The frames left before the game starts, and the frames of the whole countdown.
extern u32 gCountdown;
extern u32 gCountdownTotal;

/// @brief Whether the countdown was stopped.
extern u32 gPaused;

/// @brief Whether the user returns to Pico Launcher. All other input is ignored then.
extern u32 gLauncherRequested;

/// @brief The area that the pen presses.
extern PressedArea gPressed;

/// @brief The area that a button presses on the main screen: the part of the screen that shows the button.
extern PressedArea gPressedButton;

/// @brief The buttons that are held and were pressed on the open screen.
extern u32 gHeldKeys;

/// @brief The areas that can be touched on the bottom screen as it was last drawn.
extern TouchAreas gTouchAreas;

/// @brief Returns whether the parasite stopped: an error before the cheat menu step.
bool statusState_isFatal(const parasite_mailbox_t* box);

/// @brief Returns whether the pen or a button presses the part of the screen with the given action and value.
bool statusState_isPressed(TouchAction action, u32 value = 0);

/// @brief Returns whether an option can be used, for this game and at this step.
bool statusState_isOptionAvailable(const parasite_mailbox_t* box, u32 option);
