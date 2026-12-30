// Status screen of the parasite, on both screens (see statusScreen.h).
//
// The top screen is drawn again when the ARM7 part makes progress, the bottom screen when the user changes something.
// Only the bar of the countdown, and the bar of a button that is held in the hotkey editor, move in every frame: these
// are drawn separately (see topScreen.h and bottomScreen.h), and so is the header of the top screen when the minute
// changes. This file handles the buttons and the touch screen and decides what has to be drawn. The variables of the
// ARM9 part are in VRAM, which ignores 8-bit writes, so they are all words; text is built on the stack, which is in the
// DTCM.

#include <nds/ndstypes.h>
#include <string.h>
#include "graphics.h"
#include "uiStyle.h"
#include "keyRepeat.h"
#include "dsMode.h"
#include "statusState.h"
#include "topScreen.h"
#include "bottomScreen.h"
#include "screenBands.h"
#include "statusScreen.h"

/// @brief X, next to the buttons of KEYINPUT.
#define KEY_X                   (1u << 31)

#define REG_VCOUNT              (*(vu16*)0x04000006)
#define REG_KEYINPUT            (*(vu16*)0x04000130)

/// @brief Shortest time in frames that a part of the screen looks pressed, unless another screen opens.
#define PRESSED_FRAMES          6

/// @brief Everything that the top screen shows, without the icon that moves and the time. It is drawn again when
///        something changes.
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
    u32 listState;
    u32 listCursor;
    u32 listNumbers[ListEditor::NUMBER_COUNT];
    u32 listPosition;
    u32 listInvalid;
    u32 settingsState;
    u32 settingsCursor;
    u32 settingSlots[SETTING_SLOT_COUNT];
    u32 settingsForGame;
    u32 gameLanguages;
    u32 settingsLock;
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

// The start code of the ARM9 part runs no constructors, so the initial values must be constants.
constinit HotkeyEditor gHotkeyEditor = { };
ListEditor gListEditor;
SettingsEditor gSettingsEditor;
u32 gOption = OPTION_START;
u32 gCountdown;
u32 gCountdownTotal;
u32 gPaused;
u32 gLauncherRequested;
PressedArea gPressed;
PressedArea gPressedButton;
u32 gHeldKeys;
TouchAreas gTouchAreas;

/// @brief Whether the status screen was requested (\see statusScreen_show).
static u32 sShown;
/// @brief Whether the screens are on.
static u32 sScreensOn;

// The states that were last drawn.
static TopState sTopState;
static u32 sClockTime;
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
/// @brief Whether the pen went down on an area that it holds (\see TOUCH_SET_MODE). It then keeps holding it.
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
            return box->step > PARASITE_STEP_SD_CARD && dsMode_hasBothModes(box);
        case OPTION_HOTKEY:
            // The ARM7 part loads the saved combination before the cheat menu step.
            return box->step == PARASITE_STEP_CHEAT_MENU ||
                (box->step == PARASITE_STEP_DONE && box->installCheatMenu);
        case OPTION_LAUNCHER:
            return box->step > PARASITE_STEP_SD_CARD && box->launcherExists;
        default:
            return true;
    }
}

/// @brief Performs the action of an area that the pen or a button presses.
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
        case TOUCH_LIST_ENTRY:
            gListEditor.MoveTo(value);
            sTouchKeys = CHEAT_MENU_KEY_A;
            break;
        case TOUCH_DNS_DIGIT:
            if (gListEditor.position != value)
                gListEditor.position = value;
            else if (sTouch.pressed)
                sTouchKeys = CHEAT_MENU_KEY_UP;
            break;
        case TOUCH_OPEN_SETTINGS:
            gSettingsEditor.requested = true;
            break;
        case TOUCH_START_LAUNCHER:
            gLauncherRequested = true;
            break;
        case TOUCH_OPEN_LIST:
            if (gSettingsEditor.state == SettingsEditor::LIST)
                gSettingsEditor.OpenList(value, gListEditor);
            break;
        case TOUCH_SETTING_NEXT:
        case TOUCH_SETTING_PREVIOUS:
            if (gSettingsEditor.state == SettingsEditor::LIST)
                gSettingsEditor.Change(box, value, action == TOUCH_SETTING_NEXT);
            break;
        case TOUCH_SETTINGS_TAB:
            if (gSettingsEditor.state == SettingsEditor::LIST)
                gSettingsEditor.OpenTab(value);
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

/// @brief Tracks the pen: the area below it looks pressed. Most areas act when the pen is lifted, so that the pen can
///        still move to another area, or away from all of them.
static void updateTouch(parasite_mailbox_t* box)
{
    touch_updateInput(&sTouch, box->touchState);
    if (!sTouch.down || sTouch.pressed)
        sTouchKeys = 0;
    // The areas are those that were drawn in the previous frame.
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
    const bool lifted = sPenActive && !sTouch.down;
    if (!sTouch.down)
        sPenActive = false;
    if (gPressed.action == TOUCH_NONE)
        return;
    if (lifted && action == gPressed.action && !actsAtOnce)
        handleAction(box, action, area->value);
    // After a short tap, the area looks pressed for the minimum time.
    if (++gPressed.frames > PRESSED_FRAMES && !sTouch.down)
        gPressed.action = TOUCH_NONE;
}

/// @brief Returns the action of A on the selected option, or TOUCH_NONE if that is not possible yet.
static TouchAction getOptionAction(const parasite_mailbox_t* box)
{
    switch (gOption)
    {
        case OPTION_SETTINGS:
            return TOUCH_OPEN_SETTINGS;
        case OPTION_LAUNCHER:
            return TOUCH_START_LAUNCHER;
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

/// @brief Finds the button that was pressed on the main screen. Returns its action and sets \p key to the button.
static TouchAction findPressedButton(const parasite_mailbox_t* box, u32 keys, u32 pressed, u32& key)
{
    // A only counts if it was pressed on this screen: the launcher starts the game with A, and A also closes the
    // editors.
    key = CHEAT_MENU_KEY_A;
    if ((keys & CHEAT_MENU_KEY_A) && sSelectReleased)
    {
        const TouchAction action = getOptionAction(box);
        if (action != TOUCH_NONE)
        {
            sSelectReleased = false;
            return action;
        }
    }
    key = pressed;
    if (pressed & KEY_X)
    {
        key = KEY_X;
        return TOUCH_PAUSE;
    }
    // The other buttons only count if no other one is held.
    if (!pressed || keys != pressed)
        return TOUCH_NONE;
    if (keys == CHEAT_MENU_KEY_R)
        return TOUCH_OPEN_SETTINGS;
    if (keys == CHEAT_MENU_KEY_L && statusState_isOptionAvailable(box, OPTION_LAUNCHER))
        return TOUCH_START_LAUNCHER;
    if (keys == CHEAT_MENU_KEY_SELECT && statusState_isOptionAvailable(box, OPTION_MODE))
        return TOUCH_CHANGE_MODE;
    // The hotkey editor and the settings can already be requested while the game is prepared.
    if (keys == CHEAT_MENU_KEY_START &&
        (box->step != PARASITE_STEP_DONE || statusState_isOptionAvailable(box, OPTION_HOTKEY)))
    {
        return TOUCH_OPEN_EDITOR;
    }
    return TOUCH_NONE;
}

/// @brief Handles the buttons of the main screen that do the same as touching a part of it. They act at once, and that
///        part looks pressed as long as the button is held.
/// @param keys The buttons that are held, with \see KEY_X.
/// @param pressed The buttons that are held since this frame, with \see KEY_X.
static void updateButtons(parasite_mailbox_t* box, u32 keys, u32 pressed)
{
    if (!(keys & CHEAT_MENU_KEY_A))
        sSelectReleased = true;
    u32 key;
    const TouchAction action = findPressedButton(box, keys, pressed, key);
    if (action != TOUCH_NONE)
    {
        sPressedKey = key;
        gPressedButton = { action, 0, 0 };
        handleAction(box, action, 0);
    }
    if (gPressedButton.action != TOUCH_NONE && ++gPressedButton.frames > PRESSED_FRAMES && !(keys & sPressedKey))
        gPressedButton.action = TOUCH_NONE;
}

/// @brief Opens the requested editor, once the game is prepared. This happens after the input is handled, so the editor
///        is drawn in the frame of the request, but does not receive the button that opens it.
static void openRequestedEditor(const parasite_mailbox_t* box)
{
    if (box->step != PARASITE_STEP_DONE || statusScreen_editorActive())
        return;
    if (gHotkeyEditor.requested)
        gHotkeyEditor.Open(box);
    if (gSettingsEditor.requested && !statusScreen_editorActive())
        gSettingsEditor.Open(box);
}

/// @brief Handles the touch screen and the buttons.
static void handleInput(parasite_mailbox_t* box)
{
    if (gLauncherRequested)
        return;
    updateTouch(box);

    u32 keys = ~REG_KEYINPUT & CHEAT_MENU_KEY_MASK;
    // Only the editor in front receives the buttons. If none is open, both the hotkey editor and the settings can open.
    // In the hotkey editor, the buttons themselves are edited, so the pen does not hold any.
    if (gSettingsEditor.state == SettingsEditor::IDLE)
        gHotkeyEditor.Update(keys, box);
    keys |= sTouchKeys;
    const u32 pressed = keys & ~sPreviousKeys;
    sPreviousKeys = keys;
    gHeldKeys = (gHeldKeys & keys) | pressed;
    if (gListEditor.state != ListEditor::IDLE)
        gListEditor.Update(keys, pressed, box);
    else if (gHotkeyEditor.state == HotkeyEditor::IDLE)
        gSettingsEditor.Update(keys, pressed, box, gListEditor);
    const u32 directions = sKeyRepeat.Update(keys, pressed);
    // The hotkey editor handles X itself (\see HotkeyEditor::framesX).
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
        else if (gOption == OPTION_LAUNCHER)
            gOption = OPTION_SETTINGS;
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
    else if (gOption == OPTION_LAUNCHER)
        gOption = OPTION_SETTINGS;
    else if (gOption == OPTION_SETTINGS && statusState_isOptionAvailable(box, OPTION_LAUNCHER))
        gOption = OPTION_LAUNCHER;
}

/// @brief Adds the colors that may first be needed later to the palette before it is full. Colors that no
///        longer fit are replaced by the closest one, which should only happen to the edges of characters.
static void reserveColors()
{
    static const u32 sColors[] = { RGB_YELLOW, RGB_AMBER, RGB_RED, RGB_LIGHT_RED, RGB_GREEN, RGB_LIGHT_GREEN,
        RGB_CARD_SELECTED, RGB_CHOSEN, RGB_PRESSED, RGB_ACCENT, RGB_CYAN, RGB_WELL, RGB_TEXT, RGB_DIM,
        RGB_DISABLED, RGB_KEY, RGB_KEY_EDGE, RGB_KEY_TEXT };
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
        gHotkeyEditor.candidate, gHotkeyEditor.ResetSeconds(), gListEditor.state, gListEditor.cursor, { },
        gListEditor.position, gListEditor.invalid, gSettingsEditor.state, gSettingsEditor.cursor, { },
        gSettingsEditor.forGame, box->gameLanguages, gSettingsEditor.lock,
        gSettingsEditor.failed, gSettingsEditor.resetFrames != 0, gSettingsEditor.IsResetting(),
        gSettingsEditor.ResetSeconds(), gOption, gPressed.action, gPressed.value, gPressedButton.action, gHeldKeys,
        gHotkeyEditor.framesX != 0, gHotkeyEditor.startFrames != 0 };
    memcpy(bottom.listNumbers, gListEditor.numbers, sizeof(bottom.listNumbers));
    memcpy(bottom.settingSlots, gSettingsEditor.slots, sizeof(bottom.settingSlots));
    bool drawTop = !sScreensOn || memcmp(&top, &sTopState, sizeof(top)) != 0;
    bool drawBottom = !sScreensOn || memcmp(&bottom, &sBottomState, sizeof(bottom)) != 0;
    const u32 clockTime = box->clockTime;
    const bool drawTopHeader = !drawTop && clockTime != sClockTime;
    sClockTime = clockTime;
    if (!sScreensOn)
        reserveColors();
    if (!drawTop)
        topScreen_updateIcon(box, false);
    if (drawTop)
    {
        copyState(sTopState, top);
        topScreen_draw(box);
    }
    if (drawTopHeader)
        topScreen_drawHeader(box);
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
    if (drawTopHeader)
        ui_present(gTopCanvas, 0, HEADER_HEIGHT);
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
    const u32 listState = gListEditor.state;
    const u32 settingsState = gSettingsEditor.state;
    handleInput(box);
    openRequestedEditor(box);
    // On another screen, the pen must be lifted before it can press something.
    if (gHotkeyEditor.state != editorState || gListEditor.state != listState ||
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

bool statusScreen_launcherRequested()
{
    return gLauncherRequested;
}

bool statusScreen_restartsCountdown()
{
    return sRestartsCountdown;
}

bool statusScreen_isPaused()
{
    return gPaused || sPenActive || gPressed.action != TOUCH_NONE || gPressedButton.action != TOUCH_NONE;
}
