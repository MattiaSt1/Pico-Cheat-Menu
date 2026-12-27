// Status screen of the parasite, on both screens (see statusScreen.h).
//
// The top screen is drawn again when the arm7 part makes progress, the bottom screen when the user changes something.
// Only the bar of the countdown, and the bar of a button that is held in the hotkey editor, move in every frame: these
// are drawn on their own (see topScreen.h and bottomScreen.h). This file handles the buttons and the touch screen and
// decides what has to be drawn. The variables of the arm9 part are in VRAM, which ignores 8-bit writes, so they are all
// words; text is built on the stack, which is in the DTCM.

#include <nds/ndstypes.h>
#include <string.h>
#include "graphics.h"
#include "uiStyle.h"
#include "keyRepeat.h"
#include "dsMode.h"
#include "statusState.h"
#include "topScreen.h"
#include "bottomScreen.h"
#include "statusScreen.h"

/// @brief X, next to the buttons of KEYINPUT.
#define KEY_X                   (1u << 31)

#define REG_VCOUNT              (*(vu16*)0x04000006)
#define REG_KEYINPUT            (*(vu16*)0x04000130)

/// @brief Shortest time in frames that a part of the screen looks pressed. A shorter tap acts after this time, and
///        so does a button on the main screen.
#define PRESSED_FRAMES          6

/// @brief Everything that the top screen shows. It is drawn again when something changes.
struct TopState
{
    u32 step;
    u32 error;
    u32 bannerLoaded;
};

/// @brief Everything that the bottom screen shows, without the bar that moves.
struct BottomState
{
    u32 step;
    u32 fatal;
    u32 hotkey;
    u32 startInDsMode;
    u32 editorState;
    u32 editorCandidate;
    u32 editorResetSeconds;
    u32 dnsState;
    u32 dnsCursor;
    u32 dnsNumbers[DnsEditor::NUMBER_COUNT];
    u32 dnsPosition;
    u32 dnsInvalid;
    u32 settingsState;
    u32 settingsCursor;
    u32 settings[SETTING_COUNT];
    u32 settingsFailed;
    u32 settingsHoldsR;
    u32 settingsResetting;
    u32 settingsResetSeconds;
    u32 option;
    u32 pressedAction;
    u32 pressedValue;
    u32 pressedButton;
    u32 heldKeys;
    u32 editorHoldsX;
    u32 editorHoldsStart;
};

// The start code of the arm9 part runs no constructors, so the initial values must be constants.
constinit HotkeyEditor gHotkeyEditor = { };
DnsEditor gDnsEditor;
SettingsEditor gSettingsEditor;
u32 gOption = OPTION_START;
u32 gCountdown;
u32 gCountdownTotal;
u32 gPaused;
PressedArea gPressed;
PressedArea gPressedButton;
u32 gHeldKeys;
TouchAreas gTouchAreas;

/// @brief Whether the status screen was requested (\see statusScreen_show).
static u32 sShown;
/// @brief Whether the screens are on.
static u32 sScreensOn;

// What was last drawn.
static TopState sTopState;
static BottomState sBottomState;

/// @brief Whether the last update changed something (\see statusScreen_restartsCountdown).
static u32 sRestartsCountdown;
/// @brief Whether the user started the game.
static u32 sStartRequested;

/// @brief The button that presses \see gPressedButton.
static u32 sPressedKey;
/// @brief Whether A was released since the screen was shown, an editor closed or it was last used.
static u32 sSelectReleased;
/// @brief The buttons of the previous frame. A button that is still held from the launcher does not count as pressed.
static u32 sPreviousKeys = CHEAT_MENU_KEY_MASK;
static KeyRepeat sKeyRepeat;

static touch_input_t sTouch;
/// @brief The buttons that the pen holds.
static u32 sTouchKeys;

/// @brief Whether the pen went down on this screen. A pen that is still down from another one does nothing.
static u32 sPenActive;
/// @brief Whether the pen went down on something that it holds (\see TOUCH_SET_MODE). It then keeps holding it.
static u32 sPenHolds;

bool statusState_isFatal(const parasite_mailbox_t* box)
{
    return box->error != PARASITE_ERROR_NONE && box->step < PARASITE_STEP_CHEAT_MENU;
}

bool statusState_isPressed(TouchAction action, u32 value)
{
    return (gPressed.action == action && gPressed.value == value) ||
        (gPressedButton.action == action && gPressedButton.value == value);
}

bool statusState_isOptionAvailable(const parasite_mailbox_t* box, u32 option)
{
    switch (option)
    {
        case OPTION_MODE:
            return box->step > PARASITE_STEP_SD_CARD && dsMode_canSelect(box);
        case OPTION_HOTKEY:
            // The arm7 part loads the saved combination before the cheat menu step.
            return box->step == PARASITE_STEP_CHEAT_MENU ||
                (box->step == PARASITE_STEP_DONE && box->installCheatMenu);
        default:
            return true;
    }
}

/// @brief Does what an area does that the pen or a button presses.
static void handleAction(parasite_mailbox_t* box, TouchAction action, u32 value)
{
    switch (action)
    {
        case TOUCH_NONE:
            break;
        case TOUCH_HOLD_RESET:
            sTouchKeys = CHEAT_MENU_KEY_R;
            break;
        case TOUCH_SET_MODE:
            box->startInDsMode = value;
            break;
        case TOUCH_CHANGE_MODE:
            box->startInDsMode = !box->startInDsMode;
            break;
        case TOUCH_OPEN_EDITOR:
            gHotkeyEditor.requested = true;
            break;
        case TOUCH_START:
            sStartRequested = true;
            break;
        case TOUCH_PAUSE:
            gPaused = !gPaused;
            break;
        case TOUCH_DNS_SERVER:
            gDnsEditor.MoveTo(value);
            sTouchKeys = CHEAT_MENU_KEY_A;
            break;
        case TOUCH_DNS_DIGIT:
            if (gDnsEditor.position != value)
                gDnsEditor.position = value;
            else if (sTouch.pressed)
                sTouchKeys = CHEAT_MENU_KEY_UP;
            break;
        case TOUCH_OPEN_SETTINGS:
            gSettingsEditor.requested = true;
            break;
        case TOUCH_USE_SETTING:
            if (gSettingsEditor.state == SettingsEditor::LIST)
                gSettingsEditor.Use(value, gDnsEditor);
            break;
        case TOUCH_SETTING_NEXT:
        case TOUCH_SETTING_PREVIOUS:
            if (gSettingsEditor.state == SettingsEditor::LIST)
                gSettingsEditor.Change(value, action == TOUCH_SETTING_NEXT);
            break;
        case TOUCH_EDITOR_SAVE:
            gHotkeyEditor.Save(box);
            break;
        case TOUCH_EDITOR_EXIT:
            gHotkeyEditor.Close();
            break;
        case TOUCH_EDITOR_RESET:
            gHotkeyEditor.Reset(box);
            break;
    }
}

/// @brief Follows the pen: what is below it looks pressed. Most of it acts when the pen is lifted, so the pen can still
///        move to something else, or away from everything.
static void updateTouch(parasite_mailbox_t* box)
{
    touch_updateInput(&sTouch, box->touchState);
    if (!sTouch.down || sTouch.pressed)
        sTouchKeys = 0;
    // What the pen touches is what was drawn in the previous frame.
    const TouchArea* area = gTouchAreas.Find(sTouch.x, sTouch.y);
    const TouchAction action = area ? area->action : TOUCH_NONE;
    const bool actsAtOnce = action != TOUCH_NONE && action < TOUCH_SET_MODE;
    if (sTouch.pressed)
    {
        sPenActive = true;
        sPenHolds = actsAtOnce;
        gPressed.action = TOUCH_NONE;
    }
    if (sTouch.down && sPenActive && (actsAtOnce || !sPenHolds) &&
        (action != gPressed.action || (area && area->value != gPressed.value)))
    {
        gPressed = { action, area ? area->value : 0, 0 };
        sTouchKeys = 0;
        if (actsAtOnce)
            handleAction(box, action, area->value);
    }
    if (!sTouch.down)
        sPenActive = false;
    if (gPressed.action == TOUCH_NONE)
        return;
    gPressed.frames++;
    if (sTouch.down || gPressed.frames <= PRESSED_FRAMES)
        return;
    if (action == gPressed.action && !actsAtOnce)
        handleAction(box, action, area->value);
    gPressed.action = TOUCH_NONE;
}

/// @brief Returns what A does on the selected option, or TOUCH_NONE if that is not possible yet.
static TouchAction getOptionAction(const parasite_mailbox_t* box)
{
    switch (gOption)
    {
        case OPTION_SETTINGS:
            return TOUCH_OPEN_SETTINGS;
        case OPTION_MODE:
            return TOUCH_CHANGE_MODE;
        case OPTION_HOTKEY:
            return TOUCH_OPEN_EDITOR;
        default:
            if (box->step != PARASITE_STEP_DONE)
                return TOUCH_NONE;
            return gOption == OPTION_PAUSE ? TOUCH_PAUSE : TOUCH_START;
    }
}

/// @brief Finds the button that was pressed on the main screen. Returns what it does and sets \see sPressedKey.
static TouchAction findPressedButton(const parasite_mailbox_t* box, u32 keys, u32 pressed)
{
    // A only counts if it was pressed on this screen: the launcher starts the game with A, and A also closes the
    // editors.
    sPressedKey = CHEAT_MENU_KEY_A;
    if ((keys & CHEAT_MENU_KEY_A) && sSelectReleased)
    {
        const TouchAction action = getOptionAction(box);
        if (action != TOUCH_NONE)
        {
            sSelectReleased = false;
            return action;
        }
    }
    sPressedKey = pressed;
    if (pressed & KEY_X)
    {
        sPressedKey = KEY_X;
        return TOUCH_PAUSE;
    }
    // The other buttons only count if no other one is held.
    if (!pressed || keys != pressed)
        return TOUCH_NONE;
    if (keys == CHEAT_MENU_KEY_R)
        return TOUCH_OPEN_SETTINGS;
    if (keys == CHEAT_MENU_KEY_SELECT && statusState_isOptionAvailable(box, OPTION_MODE))
        return TOUCH_CHANGE_MODE;
    // The hotkey editor and the settings can already be asked for while the game is prepared.
    if (keys == CHEAT_MENU_KEY_START &&
        (box->step != PARASITE_STEP_DONE || statusState_isOptionAvailable(box, OPTION_HOTKEY)))
    {
        return TOUCH_OPEN_EDITOR;
    }
    return TOUCH_NONE;
}

/// @brief Handles the buttons of the main screen that do the same as touching a part of it. That part looks pressed as
///        long as the button is held.
/// @param keys The buttons that are held, with \see KEY_X.
/// @param pressed The buttons that are held since this frame, with \see KEY_X.
static void updateButtons(parasite_mailbox_t* box, u32 keys, u32 pressed)
{
    if (!(keys & CHEAT_MENU_KEY_A))
        sSelectReleased = true;
    if (gPressedButton.action == TOUCH_NONE)
        gPressedButton = { findPressedButton(box, keys, pressed), 0, 0 };
    if (gPressedButton.action == TOUCH_NONE)
        return;
    // It acts after a moment, since most of what it does shows another screen.
    if (++gPressedButton.frames == PRESSED_FRAMES)
        handleAction(box, gPressedButton.action, gPressedButton.value);
    if (gPressedButton.frames >= PRESSED_FRAMES && !(keys & sPressedKey))
        gPressedButton.action = TOUCH_NONE;
}

/// @brief Handles the touch screen and the buttons.
static void handleInput(parasite_mailbox_t* box)
{
    updateTouch(box);

    u32 keys = ~REG_KEYINPUT & CHEAT_MENU_KEY_MASK;
    // Only the editor in front gets the buttons. If none is open, both the hotkey editor and the settings can open. In
    // the hotkey editor, the buttons are what is edited, so the pen does not hold any.
    if (gSettingsEditor.state == SettingsEditor::IDLE)
        gHotkeyEditor.Update(keys, box);
    keys |= sTouchKeys;
    const u32 pressed = keys & ~sPreviousKeys;
    sPreviousKeys = keys;
    gHeldKeys = (gHeldKeys & keys) | pressed;
    if (gDnsEditor.state != DnsEditor::IDLE)
        gDnsEditor.Update(keys, pressed);
    else if (gHotkeyEditor.state == HotkeyEditor::IDLE)
        gSettingsEditor.Update(keys, pressed, box->step == PARASITE_STEP_DONE, box, gDnsEditor);
    const u32 directions = sKeyRepeat.Update(keys, pressed);
    // The hotkey editor handles X on its own (\see HotkeyEditor::framesX).
    static u32 sPreviousX;
    const u32 heldX = box->heldKeyX ? KEY_X : 0;
    const u32 pressedX = heldX & ~sPreviousX;
    sPreviousX = heldX;
    if (statusScreen_editorActive() || statusState_isFatal(box))
    {
        sSelectReleased = false;
        return;
    }
    // Up and Down move to the next option that is available, also from the last one to the first one.
    u32 move = directions & CHEAT_MENU_KEY_UP ? OPTION_ROW_COUNT - 1 : (directions & CHEAT_MENU_KEY_DOWN ? 1 : 0);
    if (move)
    {
        if (gOption == OPTION_PAUSE)
            gOption = OPTION_START;
        do
            gOption = (gOption + move) % OPTION_ROW_COUNT;
        while (!statusState_isOptionAvailable(box, gOption));
    }
    else if (!statusState_isOptionAvailable(box, gOption))
    {
        gOption = OPTION_START;
        sSelectReleased = false;
    }
    updateButtons(box, keys | heldX, pressed | pressedX);
    // Left and Right only act on the selected row, and not together with another button.
    const u32 sideKeys = CHEAT_MENU_KEY_LEFT | CHEAT_MENU_KEY_RIGHT;
    if (!(directions & sideKeys) || (keys & ~sideKeys))
        return;
    if (gOption == OPTION_MODE)
        box->startInDsMode = !box->startInDsMode;
    else if (gOption == OPTION_PAUSE)
        gOption = OPTION_START;
    else if (gOption == OPTION_START && box->step == PARASITE_STEP_DONE)
        gOption = OPTION_PAUSE;
}

/// @brief Adds the colors that may first be needed later to the palette before it is full. Colors that no
///        longer fit are replaced by the closest one, which should only happen to the edges of characters.
static void reserveColors()
{
    static const u32 sColors[] = { RGB_YELLOW, RGB_AMBER, RGB_RED, RGB_LIGHT_RED, RGB_GREEN, RGB_LIGHT_GREEN,
        RGB_CARD_SELECTED, RGB_PRESSED, RGB_ACCENT, RGB_CYAN, RGB_WELL, RGB_TEXT, RGB_DIM, RGB_DISABLED, RGB_KEY,
        RGB_KEY_EDGE, RGB_KEY_TEXT };
    for (u32 rgb : sColors)
        ui_color(rgb);
}

/// @brief Copies a state that was drawn, word by word: memcpy writes single bytes, which VRAM ignores.
template <typename T>
static void copyState(T& destination, const T& source)
{
    static_assert(sizeof(T) % sizeof(u32) == 0, "A state must only have words");
    auto to = (volatile u32*)&destination;
    auto from = (const u32*)&source;
    for (u32 i = 0; i < sizeof(T) / sizeof(u32); i++)
        to[i] = from[i];
}

/// @brief Draws what changed since the last call and copies it to the screens.
static void draw(const parasite_mailbox_t* box)
{
    TopState top = { box->step, box->error, box->bannerLoaded };
    BottomState bottom = { box->step, statusState_isFatal(box), box->hotkey, box->startInDsMode, gHotkeyEditor.state,
        gHotkeyEditor.candidate, gHotkeyEditor.ResetSeconds(), gDnsEditor.state, gDnsEditor.cursor, { },
        gDnsEditor.position, gDnsEditor.invalid, gSettingsEditor.state, gSettingsEditor.cursor, { },
        gSettingsEditor.failed, gSettingsEditor.resetFrames != 0, gSettingsEditor.IsResetting(),
        gSettingsEditor.ResetSeconds(), gOption, gPressed.action, gPressed.value, gPressedButton.action, gHeldKeys,
        gHotkeyEditor.framesX != 0, gHotkeyEditor.startFrames != 0 };
    memcpy(bottom.dnsNumbers, gDnsEditor.numbers, sizeof(bottom.dnsNumbers));
    memcpy(bottom.settings, gSettingsEditor.values, sizeof(bottom.settings));
    bool drawTop = !sScreensOn || memcmp(&top, &sTopState, sizeof(top)) != 0;
    bool drawBottom = !sScreensOn || memcmp(&bottom, &sBottomState, sizeof(bottom)) != 0;
    if (!sScreensOn)
        reserveColors();
    if (!drawTop)
        topScreen_updateIcon(box, false);
    if (drawTop)
    {
        copyState(sTopState, top);
        topScreen_draw(box);
    }
    if (drawBottom)
    {
        copyState(sBottomState, bottom);
        bottomScreen_draw(box);
    }
    u32 barTop = 0;
    u32 barBottom = 0;
    const bool drawBar = bottomScreen_drawBar(box, drawBottom, barTop, barBottom);

    if (!sScreensOn)
    {
        ui_showScreens();
        sScreensOn = true;
        topScreen_updateIcon(box, true);
        return;
    }
    if (drawTop)
    {
        ui_present(gTopCanvas);
        topScreen_updateIcon(box, true);
    }
    if (drawBottom)
        ui_present(gBottomCanvas);
    else if (drawBar)
        ui_present(gBottomCanvas, barTop, barBottom);
}

void statusScreen_show()
{
    sShown = true;
}

void statusScreen_finish()
{
    if (sScreensOn)
        ui_hideBottomScreen();
}

void statusScreen_update(parasite_mailbox_t* box)
{
    while (REG_VCOUNT == 192);
    while (REG_VCOUNT != 192);
    if (!sShown)
        return;
    const u32 option = gOption;
    const u32 startInDsMode = box->startInDsMode;
    const u32 editorState = gHotkeyEditor.state;
    const u32 dnsEditorState = gDnsEditor.state;
    const u32 settingsState = gSettingsEditor.state;
    handleInput(box);
    // On another screen, the pen must be lifted before it can press something.
    if (gHotkeyEditor.state != editorState || gDnsEditor.state != dnsEditorState ||
        gSettingsEditor.state != settingsState)
    {
        sPenActive = false;
        gPressed.action = TOUCH_NONE;
        gPressedButton.action = TOUCH_NONE;
        gHeldKeys = 0;
        sTouchKeys = 0;
    }
    sRestartsCountdown = gOption != option || box->startInDsMode != startInDsMode;
    draw(box);
}

bool statusScreen_editorActive()
{
    return gHotkeyEditor.state != HotkeyEditor::IDLE || gSettingsEditor.state != SettingsEditor::IDLE;
}

void statusScreen_setCountdown(u32 remaining, u32 total)
{
    gCountdown = remaining;
    gCountdownTotal = total;
}

bool statusScreen_startRequested()
{
    return sStartRequested;
}

bool statusScreen_restartsCountdown()
{
    return sRestartsCountdown;
}

bool statusScreen_isPaused()
{
    return gPaused || sPenActive || gPressed.action != TOUCH_NONE || gPressedButton.action != TOUCH_NONE;
}
