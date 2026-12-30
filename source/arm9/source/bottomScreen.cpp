#include <nds/ndstypes.h>
#include "core/mini-printf.h"
#include "widgets.h"
#include "screenBands.h"
#include "dsMode.h"
#include "statusState.h"
#include "statusScreen.h"
#include "listView.h"
#include "hotkeyEditorView.h"
#include "settingsView.h"
#include "bottomScreen.h"

#define MODE_CARD_Y             CONTENT_Y
#define HOTKEY_CARD_Y           86
#define OPTION_CARD_HEIGHT      46
#define OPTION_TITLE_Y          7
#define OPTION_VALUE_Y          28
#define MODE_WELL_Y             (MODE_CARD_Y + 23)
#define MODE_WELL_HEIGHT        18
#define MODE_WELL_RADIUS        8
#define MODE_WELL_BORDER        2 // around the mode that is selected
#define START_BAR_Y             137
#define START_BAR_HEIGHT        28
#define START_BAR_RADIUS        9
#define PAUSE_RIGHT             101 // the end of the part of the start bar that stops the countdown
#define START_LEFT              (SCREEN_WIDTH - PAUSE_RIGHT)

/// @brief What the start bar showed when it was last drawn: its width and the text on it.
static u32 sBarState;

static bool isEditorVisible()
{
    return gHotkeyEditor.state != HotkeyEditor::IDLE && gHotkeyEditor.state != HotkeyEditor::RETURNING;
}

static bool isListVisible()
{
    return gListEditor.state == ListEditor::LIST || gListEditor.state == ListEditor::EDIT;
}

static bool isSettingsVisible()
{
    return gSettingsEditor.state == SettingsEditor::LIST || gSettingsEditor.state == SettingsEditor::SAVING;
}

/// @brief Returns the color of the less important texts on the card of an option.
static u32 getCardTextRgb(u32 option, bool pressed)
{
    return pressed ? RGB_WHITE : (gOption == option ? RGB_TEXT : RGB_DIM);
}

/// @brief Draws one of the two modes. A mode that is not available for the game, or not known yet, is dark.
static void drawMode(u32 x, const char* name, bool selected, bool available, bool pressed)
{
    const ui_canvas_t canvas = gBottomCanvas;
    const u32 y = MODE_CARD_Y + OPTION_VALUE_Y;
    const u32 width = (CONTENT_RIGHT - CONTENT_X) / 2;
    if (pressed)
        ui_drawPressed(canvas, x, MODE_WELL_Y, width, MODE_WELL_HEIGHT, MODE_WELL_RADIUS);
    else if (selected)
    {
        ui_fillRound(canvas, x + MODE_WELL_BORDER, MODE_WELL_Y + MODE_WELL_BORDER, width - 2 * MODE_WELL_BORDER,
            MODE_WELL_HEIGHT - 2 * MODE_WELL_BORDER, MODE_WELL_RADIUS - MODE_WELL_BORDER,
            ui_color(gOption == OPTION_MODE ? RGB_ACCENT : RGB_CHOSEN));
    }
    ui_drawSmall(canvas, ui_getCenteredX(x, width, name, gFontSmall), y, name,
        selected || pressed ? RGB_WHITE : (available ? RGB_TEXT : RGB_DISABLED));
}

/// @brief Draws what a button does at the right end of the title of a card.
static void drawCardKey(u32 cardY, const char* key, u32 option, bool pressed)
{
    const char* text = " Change";
    const u32 y = cardY + OPTION_TITLE_Y;
    u32 x = CONTENT_RIGHT - ui_getKeyWidth(key) - ui_getTextWidth(text, gFontSmall);
    x = ui_drawKey(gBottomCanvas, x, y, key, pressed);
    ui_drawSmall(gBottomCanvas, x, y, text, getCardTextRgb(option, pressed));
}

static void drawModeCard(const parasite_mailbox_t* box)
{
    const ui_canvas_t canvas = gBottomCanvas;
    ui_drawCard(canvas, MODE_CARD_Y, OPTION_CARD_HEIGHT, false, gOption == OPTION_MODE);
    ui_drawSmall(canvas, CONTENT_X, MODE_CARD_Y + OPTION_TITLE_Y, "Start the game in", RGB_TEXT);
    ui_fillRound(canvas, CONTENT_X, MODE_WELL_Y, CONTENT_RIGHT - CONTENT_X, MODE_WELL_HEIGHT, MODE_WELL_RADIUS,
        ui_color(RGB_WELL));
    bool known = box->step > PARASITE_STEP_SD_CARD;
    bool canSelect = statusState_isOptionAvailable(box, OPTION_MODE);
    bool dsiMode = dsMode_startsInDsiMode(box);
    if (canSelect)
    {
        drawCardKey(MODE_CARD_Y, "Select", OPTION_MODE, statusState_isPressed(TOUCH_CHANGE_MODE));
        const u32 valueTop = MODE_WELL_Y - 1;
        gTouchAreas.Add(SCREEN_WIDTH / 2, MODE_CARD_Y, CARD_X + CARD_WIDTH, valueTop, TOUCH_CHANGE_MODE);
        const u32 bottom = MODE_CARD_Y + OPTION_CARD_HEIGHT;
        gTouchAreas.Add(CARD_X, valueTop, SCREEN_WIDTH / 2, bottom, TOUCH_SET_MODE, true);
        gTouchAreas.Add(SCREEN_WIDTH / 2, valueTop, CARD_X + CARD_WIDTH, bottom, TOUCH_SET_MODE, false);
    }
    drawMode(CONTENT_X, "DS mode", known && !dsiMode, canSelect, statusState_isPressed(TOUCH_SET_MODE, true));
    drawMode(SCREEN_WIDTH / 2, "DSi mode", known && dsiMode, canSelect, statusState_isPressed(TOUCH_SET_MODE, false));
}

static void drawHotkeyCard(const parasite_mailbox_t* box)
{
    const ui_canvas_t canvas = gBottomCanvas;
    bool pressed = statusState_isPressed(TOUCH_OPEN_EDITOR);
    ui_drawCard(canvas, HOTKEY_CARD_Y, OPTION_CARD_HEIGHT, pressed, gOption == OPTION_HOTKEY);
    ui_drawSmall(canvas, CONTENT_X, HOTKEY_CARD_Y + OPTION_TITLE_Y, "In-game menu", RGB_TEXT);
    if (box->step == PARASITE_STEP_DONE && !box->installCheatMenu)
    {
        ui_drawSmall(canvas, CONTENT_X, HOTKEY_CARD_Y + OPTION_VALUE_Y, "Not available", RGB_DIM);
        return;
    }
    // The ARM7 part loads the saved combination before the cheat menu step; until then box->hotkey is the default.
    if (box->step >= PARASITE_STEP_CHEAT_MENU)
    {
        drawCardKey(HOTKEY_CARD_Y, "Start", OPTION_HOTKEY, pressed);
        ui_drawHotkey(canvas, HOTKEY_CARD_Y + OPTION_VALUE_Y, box->hotkey);
        gTouchAreas.Add(CARD_X, HOTKEY_CARD_Y, CARD_X + CARD_WIDTH, HOTKEY_CARD_Y + OPTION_CARD_HEIGHT,
            TOUCH_OPEN_EDITOR);
    }
}

/// @brief Draws a part of the start bar, which is filled up to \p filledRight.
static void fillStartBar(u32 x, u32 width, u32 border, u32 filledRight, u32 filledRgb, u32 emptyRgb)
{
    for (u32 i = 0; i < 2; i++)
    {
        ui_fillRound(gBottomCanvas, x + border, START_BAR_Y + border, width - 2 * border, START_BAR_HEIGHT - 2 * border,
            START_BAR_RADIUS - border, ui_color(i == 0 ? emptyRgb : filledRgb), i == 0 ? SCREEN_WIDTH : filledRight);
    }
}

/// @brief Draws the part of the start bar with an option, if it is selected or pressed. Only the selected part
///        is bright.
static void drawStartBarOption(u32 x, u32 width, bool selected, bool pressed, u32 filledRight, bool paused)
{
    if (pressed)
        ui_drawPressed(gBottomCanvas, x, START_BAR_Y, width, START_BAR_HEIGHT, START_BAR_RADIUS);
    else if (selected)
    {
        ui_fillRound(gBottomCanvas, x, START_BAR_Y, width, START_BAR_HEIGHT, START_BAR_RADIUS, ui_color(RGB_WHITE));
        fillStartBar(x, width, FOCUS_BORDER, filledRight, paused ? RGB_DISABLED : RGB_ACCENT, RGB_CARD_SELECTED);
    }
}

/// @brief Draws the bar that starts the game: it first shows the progress of the parasite, then the time left. The bar
///        is already full during the last step, which prepares the cheat menu. Returns false if the bar did not change.
static bool drawStartBar(const parasite_mailbox_t* box, bool redraw)
{
    const ui_canvas_t canvas = gBottomCanvas;
    u32 step = box->step;
    bool done = step == PARASITE_STEP_DONE && gCountdownTotal != 0;
    bool paused = done && gPaused;
    u32 seconds = (gCountdown + STATUS_SCREEN_FRAMES_PER_SECOND - 1) / STATUS_SCREEN_FRAMES_PER_SECOND;
    u32 width = done ? CARD_WIDTH * gCountdown / gCountdownTotal : CARD_WIDTH * step / PARASITE_STEP_CHEAT_MENU;
    u32 state = width | (seconds << 16) | (done << 24) | (paused << 25);
    if (state == sBarState && !redraw)
        return false;
    sBarState = state;

    const u32 filledRight = CARD_X + width;
    fillStartBar(CARD_X, CARD_WIDTH, 0, filledRight, paused ? RGB_DISABLED : RGB_CHOSEN, RGB_CARD);
    const u32 textY = START_BAR_Y + (START_BAR_HEIGHT - gFontSmall->capitalHeight) / 2;
    if (!done)
    {
        drawStartBarOption(CARD_X, CARD_WIDTH, gOption == OPTION_START, false, filledRight, false);
        ui_drawCentered(canvas, textY, "Preparing the game...", gFontSmall, RGB_WHITE);
        return true;
    }
    const bool pausePressed = statusState_isPressed(TOUCH_PAUSE);
    const bool startPressed = statusState_isPressed(TOUCH_START);
    drawStartBarOption(CARD_X, PAUSE_RIGHT - CARD_X, gOption == OPTION_PAUSE, pausePressed, filledRight, paused);
    drawStartBarOption(START_LEFT, CARD_X + CARD_WIDTH - START_LEFT, gOption == OPTION_START, startPressed, filledRight,
        paused);
    const u32 white = ui_color(RGB_WHITE);
    char text[16];
    mini_snprintf(text, sizeof(text), "%u", seconds);
    const u32 largeY = START_BAR_Y + (START_BAR_HEIGHT - gFontLarge->capitalHeight) / 2;
    u32 x = ui_drawKey(canvas, CONTENT_X, textY, "X", pausePressed);
    ui_drawText(canvas, x + 7, largeY, paused ? "Paused" : "Pause", gFontLarge, white);
    ui_drawText(canvas, ui_getCenteredX(CARD_X, CARD_WIDTH, text, gFontLarge), largeY, text, gFontLarge, white);
    x = CONTENT_RIGHT - ui_getKeyWidth("A");
    ui_drawKey(canvas, x, textY, "A", startPressed);
    ui_drawText(canvas, x - 7 - ui_getTextWidth("Start", gFontLarge), largeY, "Start", gFontLarge, white);
    return true;
}

void bottomScreen_draw(const parasite_mailbox_t* box)
{
    ui_fillGradient(gBottomCanvas, 0, 0, SCREEN_WIDTH, SCREEN_HEIGHT, RGB_BACKGROUND_DARK, RGB_BACKGROUND_LIGHT);
    screenBands_drawFooter();
    gTouchAreas.Clear();
    if (isEditorVisible())
    {
        hotkeyEditorView_draw();
    }
    else if (isListVisible())
    {
        listView_draw(box);
    }
    else if (isSettingsVisible())
    {
        settingsView_draw(box);
    }
    else if (statusState_isFatal(box))
    {
        screenBands_drawHeader(gBottomCanvas, "Game start");
        ui_drawCentered(gBottomCanvas, 84, "The game can't start", gFontLarge, RGB_WHITE);
        ui_drawCentered(gBottomCanvas, 104, "The top screen shows the reason", gFontSmall, RGB_TEXT);
    }
    else
    {
        // Until it is known whether Pico Launcher is on the SD card, its place stays empty.
        const bool known = box->step > PARASITE_STEP_SD_CARD;
        screenBands_drawHeader(gBottomCanvas, known && !box->launcherExists ? "Game start" : "");
        if (statusState_isOptionAvailable(box, OPTION_LAUNCHER))
        {
            screenBands_drawHeaderButton("L", "Launcher", TOUCH_START_LAUNCHER,
                gLauncherRequested || statusState_isPressed(TOUCH_START_LAUNCHER), gOption == OPTION_LAUNCHER, true);
        }
        screenBands_drawHeaderButton("R", UI_SYMBOL_GEAR " Settings", TOUCH_OPEN_SETTINGS,
            statusState_isPressed(TOUCH_OPEN_SETTINGS), gOption == OPTION_SETTINGS);
        drawModeCard(box);
        drawHotkeyCard(box);
        if (box->step == PARASITE_STEP_DONE)
        {
            const u32 bottom = START_BAR_Y + START_BAR_HEIGHT;
            gTouchAreas.Add(CARD_X, START_BAR_Y, PAUSE_RIGHT, bottom, TOUCH_PAUSE);
            gTouchAreas.Add(PAUSE_RIGHT, START_BAR_Y, CARD_X + CARD_WIDTH, bottom, TOUCH_START);
        }
    }
}

bool bottomScreen_drawBar(const parasite_mailbox_t* box, bool redraw, u32& top, u32& bottom)
{
    if (isEditorVisible())
    {
        top = EDITOR_BAR_Y;
        bottom = EDITOR_BAR_Y + EDITOR_BAR_HEIGHT;
        return hotkeyEditorView_drawBar(redraw);
    }
    if (isListVisible() || isSettingsVisible() || statusState_isFatal(box))
        return false;
    top = START_BAR_Y;
    bottom = START_BAR_Y + START_BAR_HEIGHT;
    return drawStartBar(box, redraw);
}
