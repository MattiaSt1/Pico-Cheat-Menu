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
#include "keyRepeat.h"
#include "dsMode.h"
#include "statusState.h"
#include "topScreen.h"
#include "bottomScreen.h"
#include "statusScreen.h"

#define REG_VCOUNT              (*(vu16*)0x04000006)
#define REG_KEYINPUT            (*(vu16*)0x04000130)

/// @brief Shortest time in frames that a part of the screen looks pressed. A shorter tap acts after this time.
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
    u32 dnsServer;
    u32 dnsCustomAddress;
    u32 dnsState;
    u32 dnsCursor;
    u32 dnsNumbers[DnsEditor::NUMBER_COUNT];
    u32 dnsPosition;
    u32 dnsInvalid;
    u32 option;
    u32 pressedAction;
    u32 pressedValue;
};

HotkeyEditor gHotkeyEditor;
DnsEditor gDnsEditor;
u32 gOption = OPTION_START;
u32 gCountdown;
u32 gCountdownTotal;
u32 gPaused;
PressedArea gPressed;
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
/// @brief Whether the pen went down on something that it holds (\see TOUCH_PRESS_KEYS). It then keeps holding it.
static u32 sPenHolds;

bool statusState_isFatal(const parasite_mailbox_t* box)
{
    return box->error != PARASITE_ERROR_NONE && box->step < PARASITE_STEP_CHEAT_MENU;
}

bool statusState_isPressed(TouchAction action, u32 value)
{
    return gPressed.action == action && gPressed.value == value;
}

bool statusState_isOptionAvailable(const parasite_mailbox_t* box, u32 option)
{
    switch (option)
    {
        case OPTION_MODE:
            return box->step > PARASITE_STEP_SD_CARD && dsMode_canSelect(box);
        case OPTION_HOTKEY:
        case OPTION_DNS:
            // The arm7 part loads what was saved before the cheat menu step.
            return box->step == PARASITE_STEP_CHEAT_MENU ||
                (box->step == PARASITE_STEP_DONE && box->installCheatMenu);
        default:
            return true;
    }
}

/// @brief Does what the area does that the pen presses.
static void handleTouch(parasite_mailbox_t* box, const TouchArea& area)
{
    switch (area.action)
    {
        case TOUCH_NONE:
            break;
        case TOUCH_HOLD_KEYS:
        case TOUCH_PRESS_KEYS:
            sTouchKeys = area.value;
            break;
        case TOUCH_SET_MODE:
            box->startInDsMode = area.value;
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
            gDnsEditor.MoveTo(area.value);
            sTouchKeys = CHEAT_MENU_KEY_A;
            break;
        case TOUCH_DNS_DIGIT:
            if (gDnsEditor.position != area.value)
                gDnsEditor.position = area.value;
            else if (sTouch.pressed)
                sTouchKeys = CHEAT_MENU_KEY_UP;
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
    const bool actsAtOnce = action != TOUCH_NONE && action < TOUCH_PRESS_KEYS;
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
            handleTouch(box, *area);
    }
    if (!sTouch.down)
        sPenActive = false;
    if (gPressed.action == TOUCH_NONE)
        return;
    gPressed.frames++;
    if (sTouch.down || gPressed.frames <= PRESSED_FRAMES)
        return;
    if (action == gPressed.action && !actsAtOnce)
        handleTouch(box, *area);
    gPressed.action = TOUCH_NONE;
}

/// @brief Does what the selected option does. Returns false if that is not possible yet.
static bool useOption(parasite_mailbox_t* box)
{
    if (gOption == OPTION_MODE)
        box->startInDsMode = !box->startInDsMode;
    else if (gOption == OPTION_HOTKEY)
        gHotkeyEditor.requested = true;
    else if (box->step != PARASITE_STEP_DONE)
        return false;
    else if (gOption == OPTION_DNS)
        gDnsEditor.Open(box);
    else if (gOption == OPTION_PAUSE)
        gPaused = !gPaused;
    else
        sStartRequested = true;
    return true;
}

/// @brief Handles the touch screen and the buttons.
static void handleInput(parasite_mailbox_t* box)
{
    updateTouch(box);

    // X stops the countdown or lets it continue. In the hotkey editor, X leaves the editor instead.
    static u32 sHeldX;
    u32 heldX = box->heldKeyX;
    if (heldX && !sHeldX && !statusScreen_editorActive())
        gPaused = !gPaused;
    sHeldX = heldX;

    u32 keys = ~REG_KEYINPUT & CHEAT_MENU_KEY_MASK;
    // Only one of the editors can be open. In the hotkey editor, the buttons are what is edited, so the pen does not
    // hold any.
    if (gDnsEditor.state == DnsEditor::IDLE)
        gHotkeyEditor.Update(keys, box);
    keys |= sTouchKeys;
    if (gHotkeyEditor.state == HotkeyEditor::IDLE)
        gDnsEditor.Update(keys, box->step == PARASITE_STEP_DONE && box->installCheatMenu, box);
    const u32 directions = sKeyRepeat.Update(keys, keys & ~sPreviousKeys);
    sPreviousKeys = keys;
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
    // A only counts if it was pressed on this screen: the launcher starts the game with A, and A also closes the
    // editors.
    if (!(keys & CHEAT_MENU_KEY_A))
        sSelectReleased = true;
    else if (sSelectReleased && useOption(box))
        sSelectReleased = false;
    // Left and Right only act on the selected row, and not together with another button.
    const u32 sideKeys = CHEAT_MENU_KEY_LEFT | CHEAT_MENU_KEY_RIGHT;
    if (!(directions & sideKeys) || (keys & ~sideKeys))
        return;
    if (gOption == OPTION_MODE)
        box->startInDsMode = !box->startInDsMode;
    else if (gOption == OPTION_DNS)
        box->dnsServer = DnsEditor::GetNeighbor(box->dnsServer, directions & CHEAT_MENU_KEY_RIGHT);
    else if (gOption == OPTION_PAUSE)
        gOption = OPTION_START;
    else if (gOption == OPTION_START && box->step == PARASITE_STEP_DONE)
        gOption = OPTION_PAUSE;
}

/// @brief Draws what changed since the last call and copies it to the screens.
static void draw(const parasite_mailbox_t* box)
{
    TopState top = { box->step, box->error, box->bannerLoaded };
    BottomState bottom = { box->step, statusState_isFatal(box), box->hotkey, box->startInDsMode, gHotkeyEditor.state,
        gHotkeyEditor.candidate, gHotkeyEditor.ResetSeconds(), box->dnsServer, box->dnsCustomAddress, gDnsEditor.state,
        gDnsEditor.cursor, { }, gDnsEditor.position, gDnsEditor.invalid, gOption, gPressed.action, gPressed.value };
    memcpy(bottom.dnsNumbers, gDnsEditor.numbers, sizeof(bottom.dnsNumbers));
    bool drawTop = !sScreensOn || memcmp(&top, &sTopState, sizeof(top)) != 0;
    bool drawBottom = !sScreensOn || memcmp(&bottom, &sBottomState, sizeof(bottom)) != 0;
    if (!drawTop)
        topScreen_updateIcon(box, false);
    if (drawTop)
    {
        sTopState = top;
        topScreen_draw(box);
    }
    if (drawBottom)
    {
        sBottomState = bottom;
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
    const u32 dnsServer = box->dnsServer;
    const u32 editorState = gHotkeyEditor.state;
    const u32 dnsEditorState = gDnsEditor.state;
    handleInput(box);
    // On another screen, the pen must be lifted before it can press something.
    if (gHotkeyEditor.state != editorState || gDnsEditor.state != dnsEditorState)
    {
        sPenActive = false;
        gPressed.action = TOUCH_NONE;
        sTouchKeys = 0;
    }
    sRestartsCountdown = gOption != option || box->startInDsMode != startInDsMode || box->dnsServer != dnsServer;
    draw(box);
}

bool statusScreen_editorActive()
{
    return gHotkeyEditor.state != HotkeyEditor::IDLE || gDnsEditor.state != DnsEditor::IDLE;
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
    return gPaused || sPenActive || gPressed.action != TOUCH_NONE;
}
