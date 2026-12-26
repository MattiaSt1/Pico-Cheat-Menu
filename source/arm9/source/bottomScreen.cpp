#include <nds/ndstypes.h>
#include "core/mini-printf.h"
#include "ndsHeader.h"
#include "widgets.h"
#include "dsMode.h"
#include "statusState.h"
#include "statusScreen.h"
#include "dnsListView.h"
#include "hotkeyEditorView.h"
#include "bottomScreen.h"

/// @brief The commit of the build, passed by Build.bat (a '+' at the end means uncommitted changes).
#ifndef PARASITE_COMMIT
#define PARASITE_COMMIT         "unknown"
#endif

#define MODE_CARD_Y             6
#define HOTKEY_CARD_Y           49
#define DNS_CARD_Y              92
#define OPTION_CARD_HEIGHT      39
#define OPTION_TITLE_Y          7
#define OPTION_VALUE_Y          24
#define START_BAR_Y             137
#define START_BAR_HEIGHT        28
#define FOOTER_Y                173
#define ARROW_KEY_GAP           4 // between the two buttons that change the mode
#define START_BAR_RADIUS        9
#define PAUSE_RIGHT             101 // the end of the part of the start bar that stops the countdown
#define START_LEFT              (SCREEN_WIDTH - PAUSE_RIGHT)

/// @brief What the start bar showed when it was last drawn: its width and the text on it.
static u32 sBarState;

static bool isEditorVisible()
{
    return gHotkeyEditor.state != HotkeyEditor::IDLE && gHotkeyEditor.state != HotkeyEditor::RETURNING;
}

static bool isDnsListVisible()
{
    return gDnsEditor.state == DnsEditor::LIST || gDnsEditor.state == DnsEditor::EDIT;
}

/// @brief Returns the color of the less important texts on the card of an option.
static u32 getCardTextRgb(u32 option, bool pressed)
{
    return pressed ? RGB_WHITE : (gOption == option ? RGB_TEXT : RGB_DIM);
}

/// @brief Returns the color of a button that only does something while the given option is selected.
static u32 getSelectionKeyRgb(u32 option)
{
    return gOption == option ? RGB_KEY : RGB_KEY_EDGE;
}

/// @brief Draws the button that changes an option at the right end of its card.
static void drawChangeHint(ui_canvas_t canvas, u32 cardY, const char* key, bool pressed, u32 textRgb)
{
    const char* text = " Change";
    const u32 y = cardY + OPTION_TITLE_Y;
    u32 x = CONTENT_RIGHT - ui_getKeyWidth(key) - ui_getTextWidth(text, gFontSmall);
    x = ui_drawKey(canvas, x, y, key, pressed ? UI_KEY_WHOLE : 0);
    ui_drawSmall(canvas, x, y, text, textRgb);
}

/// @brief Draws the background of the bottom screen with the commit of the build and the version of the parasite.
static void drawBottomBackground()
{
    const ui_canvas_t canvas = gBottomCanvas;
    ui_fillGradient(canvas, 0, 0, SCREEN_WIDTH, FOOTER_Y, RGB_BACKGROUND_DARK, RGB_BACKGROUND_LIGHT);
    ui_fillRect(canvas, 0, FOOTER_Y, SCREEN_WIDTH, 1, ui_color(RGB_CARD_BORDER));
    ui_fillRect(canvas, 0, FOOTER_Y + 1, SCREEN_WIDTH, SCREEN_HEIGHT - FOOTER_Y - 1, ui_color(RGB_CARD));
    u32 x = ui_drawSmall(canvas, 10, FOOTER_Y + 6, "Commit ", RGB_DIM);
    ui_drawSmall(canvas, x, FOOTER_Y + 6, PARASITE_COMMIT, RGB_WHITE);
    ui_drawSmallRight(canvas, SCREEN_WIDTH - 10, FOOTER_Y + 6, PARASITE_VERSION, RGB_WHITE);
    ui_drawSmallRight(canvas, SCREEN_WIDTH - 10 - ui_getTextWidth(PARASITE_VERSION, gFontSmall), FOOTER_Y + 6,
        "Version ", RGB_DIM);
}

/// @brief Draws one of the two modes. A mode that is not available for the game, or not known yet, is dark.
static void drawMode(u32 x, const char* name, bool selected, bool available, bool pressed)
{
    const ui_canvas_t canvas = gBottomCanvas;
    const u32 y = MODE_CARD_Y + OPTION_VALUE_Y;
    const u32 width = (CONTENT_RIGHT - CONTENT_X) / 2;
    if (pressed)
        ui_drawPressed(canvas, x, y - 4, width, 16, 7);
    else if (selected)
        ui_fillRound(canvas, x + 2, y - 2, width - 4, 12, 5, ui_color(RGB_ACCENT));
    ui_drawSmall(canvas, ui_getCenteredX(x, width, name, gFontSmall), y, name,
        selected || pressed ? RGB_WHITE : (available ? RGB_TEXT : RGB_DISABLED));
}

/// @brief Draws the two buttons that change the mode. Each of them can be touched.
static void drawModeKeys()
{
    const ui_canvas_t canvas = gBottomCanvas;
    const char* text = " Change";
    const u32 y = MODE_CARD_Y + OPTION_TITLE_Y;
    const u32 textX = CONTENT_RIGHT - ui_getTextWidth(text, gFontSmall);
    const u32 rightX = textX - ui_getKeyWidth(UI_SYMBOL_RIGHT);
    const u32 leftX = rightX - ARROW_KEY_GAP - ui_getKeyWidth(UI_SYMBOL_LEFT);
    bool leftPressed = statusState_isPressed(TOUCH_CHANGE_MODE, CHEAT_MENU_KEY_LEFT);
    bool rightPressed = statusState_isPressed(TOUCH_CHANGE_MODE, CHEAT_MENU_KEY_RIGHT);
    const u32 rgb = getSelectionKeyRgb(OPTION_MODE);
    ui_drawKey(canvas, leftX, y, UI_SYMBOL_LEFT, leftPressed ? UI_KEY_WHOLE : 0, rgb);
    ui_drawKey(canvas, rightX, y, UI_SYMBOL_RIGHT, rightPressed ? UI_KEY_WHOLE : 0, rgb);
    ui_drawSmall(canvas, textX, y, text, getCardTextRgb(OPTION_MODE, leftPressed || rightPressed));
    const u32 middle = rightX - ARROW_KEY_GAP / 2;
    const u32 bottom = MODE_CARD_Y + OPTION_VALUE_Y - 5;
    gTouchAreas.Add(leftX - 8, MODE_CARD_Y, middle, bottom, TOUCH_CHANGE_MODE, CHEAT_MENU_KEY_LEFT);
    gTouchAreas.Add(middle, MODE_CARD_Y, textX + 3, bottom, TOUCH_CHANGE_MODE, CHEAT_MENU_KEY_RIGHT);
}

static void drawModeCard(const parasite_mailbox_t* box)
{
    const ui_canvas_t canvas = gBottomCanvas;
    ui_drawCard(canvas, MODE_CARD_Y, OPTION_CARD_HEIGHT, false, gOption == OPTION_MODE);
    ui_drawSmall(canvas, CONTENT_X, MODE_CARD_Y + OPTION_TITLE_Y, "Start the game in", RGB_TEXT);
    ui_fillRound(canvas, CONTENT_X, MODE_CARD_Y + OPTION_VALUE_Y - 4, CONTENT_RIGHT - CONTENT_X, 16, 7,
        ui_color(RGB_WELL));
    // Like the real Pico Loader: DSi mode if the console runs in DSi mode and the game supports it. A game that
    // supports both modes can be set to DS mode.
    bool known = box->step > PARASITE_STEP_SD_CARD;
    bool canSelect = statusState_isOptionAvailable(box, OPTION_MODE);
    bool dsiMode = dsMode_isConsoleInDsiMode() && (box->romUnitCode & NDS_HEADER_UNIT_CODE_SUPPORTS_DSI_MODE) &&
        !(canSelect && box->startInDsMode);
    if (canSelect)
    {
        drawModeKeys();
        const u32 valueTop = MODE_CARD_Y + OPTION_VALUE_Y - 5;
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
    // The arm7 part loads the saved combination before the cheat menu step; until then box->hotkey is the default.
    if (box->step >= PARASITE_STEP_CHEAT_MENU)
    {
        drawChangeHint(canvas, HOTKEY_CARD_Y, "Start", pressed, getCardTextRgb(OPTION_HOTKEY, pressed));
        ui_drawHotkey(canvas, HOTKEY_CARD_Y + OPTION_VALUE_Y, box->hotkey);
        gTouchAreas.Add(CARD_X, HOTKEY_CARD_Y, CARD_X + CARD_WIDTH, HOTKEY_CARD_Y + OPTION_CARD_HEIGHT,
            TOUCH_OPEN_EDITOR);
    }
}

static void drawDnsCard(const parasite_mailbox_t* box)
{
    const ui_canvas_t canvas = gBottomCanvas;
    bool pressed = statusState_isPressed(TOUCH_PRESS_KEYS, CHEAT_MENU_KEY_SELECT);
    ui_drawCard(canvas, DNS_CARD_Y, OPTION_CARD_HEIGHT, pressed, gOption == OPTION_DNS);
    ui_drawSmall(canvas, CONTENT_X, DNS_CARD_Y + OPTION_TITLE_Y, "DNS", RGB_TEXT);
    // The game gets the DNS server through the cheat list.
    if (box->step == PARASITE_STEP_DONE && !box->installCheatMenu)
    {
        ui_drawSmall(canvas, CONTENT_X, DNS_CARD_Y + OPTION_VALUE_Y, "Not available", RGB_DIM);
        return;
    }
    // The arm7 part loads the last choice before the cheat menu step.
    if (box->step < PARASITE_STEP_CHEAT_MENU)
        return;
    const u32 textRgb = getCardTextRgb(OPTION_DNS, pressed);
    drawChangeHint(canvas, DNS_CARD_Y, "Select", pressed, textRgb);
    gTouchAreas.Add(CARD_X, DNS_CARD_Y, CARD_X + CARD_WIDTH, DNS_CARD_Y + OPTION_CARD_HEIGHT, TOUCH_PRESS_KEYS,
        CHEAT_MENU_KEY_SELECT);
    const u32 y = DNS_CARD_Y + OPTION_VALUE_Y;
    u32 server = box->dnsServer;
    ui_drawSmall(canvas, CONTENT_X, y, dnsListView_getServerName(server),
        server == DNS_SERVER_DEFAULT ? RGB_LIGHT_GREEN : RGB_WHITE);
    if (box->wifiConnectionCount == 0)
    {
        ui_drawSmallRight(canvas, CONTENT_RIGHT, y, "No Wi-Fi connection", RGB_YELLOW);
        return;
    }
    char address[16];
    dnsListView_getAddressText(box, server, address, sizeof(address));
    ui_drawSmallRight(canvas, CONTENT_RIGHT, y, address, textRgb);
}

/// @brief Draws a part of the start bar, which is filled up to \p filledRight.
static void fillStartBar(u32 x, u32 width, u32 border, u32 filledRight, u32 filledRgb)
{
    for (u32 i = 0; i < 2; i++)
    {
        ui_fillRound(gBottomCanvas, x + border, START_BAR_Y + border, width - 2 * border, START_BAR_HEIGHT - 2 * border,
            START_BAR_RADIUS - border, ui_color(i == 0 ? RGB_CARD : filledRgb), i == 0 ? SCREEN_WIDTH : filledRight);
    }
}

/// @brief Draws the part of the start bar with an option, if it is selected or pressed.
static void drawStartBarOption(u32 x, u32 width, bool selected, bool pressed, u32 filledRight, u32 filledRgb)
{
    if (pressed)
        ui_drawPressed(gBottomCanvas, x, START_BAR_Y, width, START_BAR_HEIGHT, START_BAR_RADIUS);
    else if (selected)
    {
        ui_fillRound(gBottomCanvas, x, START_BAR_Y, width, START_BAR_HEIGHT, START_BAR_RADIUS, ui_color(RGB_CYAN));
        fillStartBar(x, width, 2, filledRight, filledRgb);
    }
}

/// @brief Draws the bar that starts the game: the progress of the parasite, then the time left. The bar is already full
///        in the last step, in which the parasite looks for the cheats of the game. Returns false if the bar did not
///        change.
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
    const u32 filledRgb = paused ? RGB_DISABLED : RGB_ACCENT;
    fillStartBar(CARD_X, CARD_WIDTH, 0, filledRight, filledRgb);
    const u32 textY = START_BAR_Y + (START_BAR_HEIGHT - gFontSmall->capitalHeight) / 2;
    if (!done)
    {
        drawStartBarOption(CARD_X, CARD_WIDTH, gOption == OPTION_START, false, filledRight, filledRgb);
        ui_drawCentered(canvas, textY, "Preparing the game...", gFontSmall, RGB_WHITE);
        return true;
    }
    const bool pausePressed = statusState_isPressed(TOUCH_PAUSE);
    const bool startPressed = statusState_isPressed(TOUCH_START);
    drawStartBarOption(CARD_X, PAUSE_RIGHT - CARD_X, gOption == OPTION_PAUSE, pausePressed, filledRight, filledRgb);
    drawStartBarOption(START_LEFT, CARD_X + CARD_WIDTH - START_LEFT, gOption == OPTION_START, startPressed, filledRight,
        filledRgb);
    const u32 white = ui_color(RGB_WHITE);
    char text[16];
    mini_snprintf(text, sizeof(text), "%u", seconds);
    const u32 largeY = START_BAR_Y + (START_BAR_HEIGHT - gFontLarge->capitalHeight) / 2;
    u32 x = ui_drawKey(canvas, CONTENT_X, textY, "X", pausePressed ? UI_KEY_WHOLE : 0);
    ui_drawText(canvas, x + 7, largeY, paused ? "Paused" : "Pause", gFontLarge, white);
    ui_drawText(canvas, ui_getCenteredX(CARD_X, CARD_WIDTH, text, gFontLarge), largeY, text, gFontLarge, white);
    x = CONTENT_RIGHT - ui_getKeyWidth("A");
    ui_drawKey(canvas, x, textY, "A", startPressed ? UI_KEY_WHOLE : 0, getSelectionKeyRgb(OPTION_START));
    ui_drawText(canvas, x - 7 - ui_getTextWidth("Start", gFontLarge), largeY, "Start", gFontLarge, white);
    return true;
}

void bottomScreen_draw(const parasite_mailbox_t* box)
{
    drawBottomBackground();
    gTouchAreas.Clear();
    if (isEditorVisible())
    {
        hotkeyEditorView_draw();
    }
    else if (isDnsListVisible())
    {
        dnsListView_draw(box);
    }
    else if (statusState_isFatal(box))
    {
        ui_drawCentered(gBottomCanvas, 74, "The game can't start", gFontLarge, RGB_WHITE);
        ui_drawCentered(gBottomCanvas, 94, "The top screen shows the reason", gFontSmall, RGB_TEXT);
    }
    else
    {
        drawModeCard(box);
        drawHotkeyCard(box);
        drawDnsCard(box);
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
    if (isDnsListVisible() || statusState_isFatal(box))
        return false;
    top = START_BAR_Y;
    bottom = START_BAR_Y + START_BAR_HEIGHT;
    return drawStartBar(box, redraw);
}
