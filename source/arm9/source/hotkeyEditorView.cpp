#include <nds/ndstypes.h>
#include "core/mini-printf.h"
#include "widgets.h"
#include "screenBands.h"
#include "statusState.h"
#include "hotkeyEditorView.h"

#define EDITOR_CARD_Y           CONTENT_Y
#define EDITOR_MESSAGE_Y        90
#define EDITOR_HELP_Y           109
#define EDITOR_HELP_HEIGHT      18

/// @brief The width of the bar that was last drawn.
static u32 sBarWidth;

/// @brief Draws a line of the help of the hotkey editor, which can be touched.
/// @param held Whether the button is held.
static void drawEditorHelp(u32 y, const char* key, const char* text, u32 rgb, TouchAction action, bool held)
{
    const ui_canvas_t canvas = gBottomCanvas;
    const bool pressed = held || statusState_isPressed(action);
    if (pressed)
        ui_drawPressed(canvas, CARD_X, y - 5, CARD_WIDTH, EDITOR_HELP_HEIGHT, 7);
    u32 x = ui_drawKey(canvas, CONTENT_X, y, key, pressed);
    ui_drawSmall(canvas, x + 6, y, text, pressed ? RGB_WHITE : rgb);
    gTouchAreas.Add(0, y - 5, SCREEN_WIDTH, y - 5 + EDITOR_HELP_HEIGHT, action);
}

void hotkeyEditorView_draw()
{
    const ui_canvas_t canvas = gBottomCanvas;
    screenBands_drawHeader(canvas, "Change Hotkey");
    ui_drawCard(canvas, EDITOR_CARD_Y, 48);
    ui_drawSmall(canvas, CONTENT_X, EDITOR_CARD_Y + 9, "New combination", RGB_TEXT);
    if (gHotkeyEditor.candidate)
        ui_drawHotkey(canvas, EDITOR_CARD_Y + 28, gHotkeyEditor.candidate);
    else
        ui_drawSmall(canvas, CONTENT_X, EDITOR_CARD_Y + 28, "...", RGB_DIM);

    bool canSave = false;
    const char* message = "Press a button to add or remove it";
    u32 messageRgb = RGB_TEXT;
    switch (gHotkeyEditor.state)
    {
        case HotkeyEditor::CAPTURE:
        case HotkeyEditor::FAILED:
            canSave = cheatMenuHotkey_isValid(gHotkeyEditor.candidate);
            if (gHotkeyEditor.state == HotkeyEditor::FAILED)
            {
                message = "Can't save to SD: old hotkey still active";
                messageRgb = RGB_LIGHT_RED;
            }
            else if (gHotkeyEditor.candidate && !canSave)
            {
                message = "These buttons can't be held together";
                messageRgb = RGB_LIGHT_RED;
            }
            break;
        case HotkeyEditor::SAVING:
            message = "Saving to SD...";
            messageRgb = RGB_WHITE;
            break;
        case HotkeyEditor::SAVED:
            message = "Hotkey saved";
            messageRgb = RGB_LIGHT_GREEN;
            break;
        default:
            message = "Release all buttons";
            messageRgb = RGB_WHITE;
            break;
    }
    ui_drawCentered(canvas, EDITOR_MESSAGE_Y, message, gFontSmall, messageRgb);
    if (gHotkeyEditor.state == HotkeyEditor::SAVING || gHotkeyEditor.state == HotkeyEditor::CLOSING)
        return;

    u32 y = EDITOR_HELP_Y;
    if (gHotkeyEditor.state == HotkeyEditor::SAVED)
        drawEditorHelp(y, "A", "Continue", RGB_WHITE, TOUCH_EDITOR_EXIT, gHeldKeys & CHEAT_MENU_KEY_A);
    else if (canSave)
        drawEditorHelp(y, "Start", "Hold 1 second to save to SD", RGB_WHITE, TOUCH_EDITOR_SAVE,
            gHotkeyEditor.startFrames != 0);
    y += EDITOR_HELP_HEIGHT;
    // After a save there is nothing left to cancel.
    if (gHotkeyEditor.state != HotkeyEditor::SAVED)
        drawEditorHelp(y, "X", "Press to exit without saving", RGB_WHITE, TOUCH_EDITOR_EXIT,
            gHotkeyEditor.framesX != 0 && !gHotkeyEditor.ResetSeconds());
    y += EDITOR_HELP_HEIGHT;
    if (gHotkeyEditor.ResetSeconds())
    {
        char countdown[32];
        mini_snprintf(countdown, sizeof(countdown), "Reset to default in %u...", gHotkeyEditor.ResetSeconds());
        drawEditorHelp(y, "X", countdown, RGB_YELLOW, TOUCH_EDITOR_RESET, true);
    }
    else
        drawEditorHelp(y, "X", "Hold 3 seconds to reset to default", RGB_TEXT, TOUCH_EDITOR_RESET, false);
}

bool hotkeyEditorView_drawBar(bool redraw)
{
    const ui_canvas_t canvas = gBottomCanvas;
    u32 width = 0;
    u32 rgb = RGB_GREEN;
    if (gHotkeyEditor.ResetSeconds())
    {
        width = CARD_WIDTH * gHotkeyEditor.framesX / HotkeyEditor::RESET_HOLD_FRAMES;
        rgb = RGB_ACCENT;
    }
    else if (gHotkeyEditor.startFrames && cheatMenuHotkey_isValid(gHotkeyEditor.candidate))
    {
        width = CARD_WIDTH * gHotkeyEditor.startFrames / HotkeyEditor::SAVE_HOLD_FRAMES;
    }
    if (width == sBarWidth && !redraw)
        return false;
    sBarWidth = width;
    ui_fillRound(canvas, CARD_X, EDITOR_BAR_Y, CARD_WIDTH, EDITOR_BAR_HEIGHT, 2, ui_color(RGB_CARD));
    if (width != 0)
        ui_fillRound(canvas, CARD_X, EDITOR_BAR_Y, CARD_WIDTH, EDITOR_BAR_HEIGHT, 2, ui_color(rgb), CARD_X + width);
    return true;
}
