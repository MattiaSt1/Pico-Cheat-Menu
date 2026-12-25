// Status screen of the parasite, on both screens (see statusScreen.h).
//
// The top screen is drawn again when the arm7 part makes progress, the bottom screen when the user changes something.
// Only the bar of the countdown, and the bar of a button that is held in the hotkey editor, move in every frame: these
// are drawn on their own. The variables of the arm9 part are in VRAM, which ignores 8-bit writes, so they are all
// words; text is built on the stack, which is in the DTCM.

#include <nds/ndstypes.h>
#include <string.h>
#include "core/mini-printf.h"
#include "../../include/picoLoader7.h"
#include "ndsHeader.h"
#include "uiStyle.h"
#include "graphics.h"
#include "statusScreen.h"
#include "hotkeyEditor.h"
#include "dnsEditor.h"
#include "touchAreas.h"
#include "dsMode.h"

#define REG_VCOUNT              (*(vu16*)0x04000006)
#define REG_KEYINPUT            (*(vu16*)0x04000130)

/// @brief The commit of the build, passed by Build.bat (a '+' at the end means uncommitted changes).
#ifndef PARASITE_COMMIT
#define PARASITE_COMMIT         "unknown"
#endif

// Both screens have cards of this width.
#define CARD_X                  8
#define CARD_WIDTH              (SCREEN_WIDTH - 2 * CARD_X)
#define CARD_RADIUS             7
#define CONTENT_X               18
#define CONTENT_RIGHT           (SCREEN_WIDTH - CONTENT_X)

// The top screen.
#define HEADER_HEIGHT           27
#define GAME_CARD_Y             35
#define GAME_CARD_HEIGHT        56
#define STEPS_CARD_Y            98
#define STEPS_CARD_HEIGHT       59
#define STEP_HEIGHT             17
#define MESSAGE_Y               164
#define MESSAGE_LINE_HEIGHT     14
#define MESSAGE_WIDTH           (SCREEN_WIDTH - 2 * CONTENT_X)

// The bottom screen.
#define MODE_CARD_Y             6
#define HOTKEY_CARD_Y           49
#define DNS_CARD_Y              92
#define OPTION_CARD_HEIGHT      39
#define OPTION_TITLE_Y          8
#define OPTION_VALUE_Y          24
#define START_BAR_Y             137
#define START_BAR_HEIGHT        28
#define FOOTER_Y                173
#define KEY_HEIGHT              15
#define PAUSE_X                 160 // the part of the start bar that stops the countdown when it is touched

// The hotkey editor, on the bottom screen.
#define EDITOR_CARD_Y           32
#define EDITOR_MESSAGE_Y        90
#define EDITOR_HELP_Y           109
#define EDITOR_HELP_HEIGHT      18
#define EDITOR_BAR_Y            164
#define EDITOR_BAR_HEIGHT       5

// The list of DNS servers, on the bottom screen.
#define DNS_LIST_Y              27
#define DNS_LIST_ROW_HEIGHT     18
#define DNS_LIST_DEFAULT_HEIGHT 29 // the recommended server has two lines of text
#define DNS_LIST_HEIGHT         ((DNS_SERVER_COUNT - 1) * DNS_LIST_ROW_HEIGHT + DNS_LIST_DEFAULT_HEIGHT + 6)
#define DNS_LIST_NAME_X         34
#define DNS_LIST_TEXT_Y         6
#define DNS_HELP_Y              158
#define DNS_HELP_TOUCH_TOP      9 // above and below the text
#define DNS_HELP_TOUCH_BOTTOM   16

/// @brief Longest text that is copied from the rom or from its path, with the 0 at the end.
#define TEXT_BUFFER_SIZE        128

static u32 sShown;
static u32 sScreensOn;
static HotkeyEditor sEditor;
static DnsEditor sDnsEditor;
static u32 sCountdown;
static u32 sCountdownTotal;
/// @brief Whether A was released since the screen was shown (or since an editor closed), and whether it was then
///        pressed to start the game.
static u32 sStartReleased;
static u32 sStartRequested;
/// @brief Whether Left and Right were released since the screen was shown, an editor closed or they last changed
///        the mode.
static u32 sModeKeysReleased;
/// @brief Whether the countdown was stopped with the touch screen.
static u32 sPaused;
static touch_input_t sTouch;
static TouchAreas sTouchAreas;
/// @brief The buttons that the pen holds.
static u32 sTouchKeys;

/// @brief Everything that the screens show. A screen is drawn again when its part changes.
struct TopState
{
    u32 step;
    u32 error;
    u32 bannerLoaded;
};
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
};
static TopState sTopState;
static BottomState sBottomState;
/// @brief The width of the bar that was last drawn, together with the text on it.
static u32 sBarState;

static bool isEditorVisible()
{
    return sEditor.state != HotkeyEditor::IDLE && sEditor.state != HotkeyEditor::RETURNING;
}

static bool isDnsListVisible()
{
    return sDnsEditor.state == DnsEditor::LIST || sDnsEditor.state == DnsEditor::EDIT;
}

/// @brief Returns whether the parasite stopped: an error before the cheat menu step.
static bool isFatal(const parasite_mailbox_t* box)
{
    return box->error != PARASITE_ERROR_NONE && box->step < PARASITE_STEP_CHEAT_MENU;
}

static u32 drawSmall(ui_canvas_t canvas, u32 x, u32 y, const char* text, u32 rgb, u32 right = SCREEN_WIDTH)
{
    return ui_drawText(canvas, x, y, text, gFontSmall, ui_color(rgb), right);
}

static void drawSmallRight(ui_canvas_t canvas, u32 right, u32 y, const char* text, u32 rgb)
{
    drawSmall(canvas, right - ui_getTextWidth(text, gFontSmall), y, text, rgb);
}

static void drawCentered(ui_canvas_t canvas, u32 y, const char* text, const ui_font_t* font, u32 rgb)
{
    u32 width = ui_getTextWidth(text, font);
    u32 x = width < CARD_WIDTH ? (SCREEN_WIDTH - width) / 2 : CARD_X;
    ui_drawText(canvas, x, y, text, font, ui_color(rgb), CARD_X + CARD_WIDTH);
}

static void drawCard(ui_canvas_t canvas, u32 y, u32 height)
{
    ui_fillRound(canvas, CARD_X, y, CARD_WIDTH, height, CARD_RADIUS, ui_color(RGB_CARD_BORDER));
    ui_fillRound(canvas, CARD_X + 1, y + 1, CARD_WIDTH - 2, height - 2, CARD_RADIUS - 1, ui_color(RGB_CARD));
}

static u32 getKeyWidth(const char* name)
{
    u32 width = ui_getTextWidth(name, gFontSmall) + 9;
    return width < KEY_HEIGHT ? KEY_HEIGHT : width;
}

/// @brief Draws a button of the console, with its text centered at the height of text at \p y. A and B, and other
///        buttons with a short name, are round. Returns the x position after the button.
static u32 drawKey(ui_canvas_t canvas, u32 x, u32 y, const char* name)
{
    u32 width = getKeyWidth(name);
    u32 textWidth = ui_getTextWidth(name, gFontSmall);
    ui_fillRound(canvas, x, y - 3, width, KEY_HEIGHT, 7, ui_color(RGB_KEY_EDGE));
    ui_fillRound(canvas, x, y - 4, width, KEY_HEIGHT, 7, ui_color(RGB_KEY));
    drawSmall(canvas, x + (width - textWidth + 1) / 2, y, name, RGB_KEY_TEXT);
    return x + width;
}

/// @brief Draws what a button does, such as "Hold (X) Pause", so that it ends at \p right.
static void drawKeyHint(ui_canvas_t canvas, u32 right, u32 y, const char* before, const char* key, const char* after)
{
    u32 x = right - ui_getTextWidth(before, gFontSmall) - getKeyWidth(key) - ui_getTextWidth(after, gFontSmall);
    x = drawSmall(canvas, x, y, before, RGB_DIM);
    x = drawKey(canvas, x, y, key);
    drawSmall(canvas, x, y, after, RGB_DIM);
}

/// @brief Draws a button and what it does. Touching them holds the button \p key, or \p secondKey if the right half of
///        a button with two directions is touched. Returns the x position for the next button.
static u32 drawKeyHelp(ui_canvas_t canvas, u32 x, u32 y, const char* name, const char* text, u32 key, u32 secondKey = 0)
{
    const u32 left = x - 3;
    const u32 top = y - DNS_HELP_TOUCH_TOP;
    const u32 bottom = y + DNS_HELP_TOUCH_BOTTOM;
    const u32 middle = x + getKeyWidth(name) / 2;
    x = drawKey(canvas, x, y, name);
    x = drawSmall(canvas, x + 3, y, text, RGB_TEXT) + 7;
    if (secondKey)
        sTouchAreas.Add(left, top, middle, bottom, TOUCH_HOLD_KEYS, key);
    sTouchAreas.Add(secondKey ? middle : left, top, x - 3, bottom, TOUCH_HOLD_KEYS, secondKey ? secondKey : key);
    return x;
}

/// @brief Draws the buttons of a combination, with "+" between them if there is room.
static void drawHotkey(ui_canvas_t canvas, u32 y, u32 hotkey)
{
    static const struct { u32 key; const char* name; } sButtons[] =
    {
        { CHEAT_MENU_KEY_L, "L" }, { CHEAT_MENU_KEY_R, "R" },
        { CHEAT_MENU_KEY_UP, UI_SYMBOL_UP }, { CHEAT_MENU_KEY_DOWN, UI_SYMBOL_DOWN },
        { CHEAT_MENU_KEY_LEFT, UI_SYMBOL_LEFT }, { CHEAT_MENU_KEY_RIGHT, UI_SYMBOL_RIGHT },
        { CHEAT_MENU_KEY_A, "A" }, { CHEAT_MENU_KEY_B, "B" },
        { CHEAT_MENU_KEY_START, "Start" }, { CHEAT_MENU_KEY_SELECT, "Select" }
    };
    const u32 plusWidth = ui_getTextWidth("+", gFontSmall) + 6;
    u32 width = 0;
    for (const auto& button : sButtons)
    {
        if (hotkey & button.key)
            width += (width ? plusWidth : 0) + getKeyWidth(button.name);
    }
    bool showPlus = width <= CONTENT_RIGHT - CONTENT_X;
    u32 x = CONTENT_X;
    for (const auto& button : sButtons)
    {
        if (!(hotkey & button.key))
            continue;
        if (x != CONTENT_X)
        {
            if (showPlus)
                drawSmall(canvas, x + 3, y, "+", RGB_DIM);
            x += showPlus ? plusWidth : 3;
        }
        x = drawKey(canvas, x, y, button.name);
    }
}

/// @brief Converts a character to Latin-1, the characters of the fonts.
static char toLatin1(u32 codePoint)
{
    if (codePoint == 0x2019)
        return '\'';
    if (codePoint == 0x2013 || codePoint == 0x2014)
        return '-';
    return (codePoint >= 0x20 && codePoint < 0x7F) || (codePoint >= 0xA0 && codePoint <= 0xFF) ? (char)codePoint : '?';
}

/// @brief Copies the file name of the game (UTF-8) from its path.
static void getFileName(const char* path, char* text)
{
    const char* slash = strrchr(path, '/');
    auto name = (const u8*)(slash ? slash + 1 : path);
    u32 length = 0;
    while (*name != 0 && length < TEXT_BUFFER_SIZE - 1)
    {
        u32 codePoint = *name++;
        if (codePoint >= 0x80)
        {
            u32 continuationBytes = codePoint >= 0xF0 ? 3 : (codePoint >= 0xE0 ? 2 : 1);
            codePoint &= 0x3F >> continuationBytes;
            for (; continuationBytes != 0 && (*name & 0xC0) == 0x80; continuationBytes--)
                codePoint = (codePoint << 6) | (*name++ & 0x3F);
        }
        text[length++] = toLatin1(codePoint);
    }
    text[length] = 0;
}

/// @brief Copies the title of the game from its banner and returns its lines. Returns 0 lines if the title is empty or
///        in characters that the fonts do not have.
static u32 getTitleLines(const parasite_banner_t* banner, char* text, const char* lines[3])
{
    u32 lineCount = 0;
    u32 length = 0;
    u32 unknown = 0;
    bool lineStart = true;
    for (u32 i = 0; i < 128 && banner->title[i] != 0 && length < TEXT_BUFFER_SIZE - 1; i++)
    {
        u32 c = banner->title[i];
        if (c == '\n' || c == '\r')
        {
            if (!lineStart)
                text[length++] = 0;
            lineStart = true;
            continue;
        }
        if (lineStart)
        {
            if (c == ' ')
                continue;
            if (lineCount == 3)
                break;
            lines[lineCount++] = text + length;
            lineStart = false;
        }
        text[length] = toLatin1(c);
        if (text[length++] == '?' && c != '?')
            unknown++;
    }
    text[length] = 0;
    return unknown > length / 4 ? 0 : lineCount;
}

/// @brief Splits text into lines that are at most \p width pixels wide in the small font, at spaces if possible. The
///        last of the \p maximumLines lines keeps the rest of the text. Changes \p text, which must have room for one
///        more character per line. Returns the number of lines.
static u32 wrapText(char* text, u32 width, const char** lines, u32 maximumLines)
{
    u32 lineCount = 0;
    lines[lineCount++] = text;
    while (lineCount < maximumLines && ui_getTextWidth(text, gFontSmall) > width)
    {
        // The longest start of the text that fits, up to its last space.
        u32 length = 0;
        u32 lastSpace = 0;
        u32 lineWidth = 0;
        while (true)
        {
            const char c[2] = { text[length], 0 };
            lineWidth += ui_getTextWidth(c, gFontSmall);
            if (lineWidth > width)
                break;
            if (c[0] == ' ')
                lastSpace = length;
            length++;
        }
        if (lastSpace != 0)
        {
            text[lastSpace] = 0;
            text += lastSpace + 1;
        }
        else
        {
            memmove(text + length + 1, text + length, strlen(text + length) + 1);
            text[length] = 0;
            text += length + 1;
        }
        lines[lineCount++] = text;
    }
    return lineCount;
}

/// @brief Draws the card with the icon and the title of the game, or its file name if the rom has no title. Returns
///        whether the title is shown.
static bool drawGameCard(const parasite_mailbox_t* box)
{
    const ui_canvas_t canvas = gTopCanvas;
    drawCard(canvas, GAME_CARD_Y, GAME_CARD_HEIGHT);
    u32 x = CONTENT_X;
    char text[TEXT_BUFFER_SIZE + 3];
    const char* lines[3];
    u32 lineCount = 0;
    if (box->bannerLoaded)
    {
        const u32 y = GAME_CARD_Y + (GAME_CARD_HEIGHT - 40) / 2;
        ui_fillRound(canvas, CARD_X + 8, y, 40, 40, 6, ui_color(RGB_WELL));
        ui_drawIcon(canvas, CARD_X + 12, y + 4, box->banner.iconTiles, box->banner.iconPalette);
        x = CARD_X + 58;
        lineCount = getTitleLines(&box->banner, text, lines);
    }
    bool hasTitle = lineCount != 0;
    if (!hasTitle)
    {
        getFileName(((const pload_header7_t*)box->launcherHeader)->loadParams.romPath, text);
        lines[0] = text;
        lineCount = 1;
    }

    // The first line is large if it fits. The last one of several lines is the publisher. A text of a single line is
    // wrapped if it is too long.
    const u32 lineHeight = 14;
    bool large = x + ui_getTextWidth(lines[0], gFontLarge) <= CONTENT_RIGHT;
    bool hasPublisher = lineCount > 1;
    if (!hasPublisher && !large)
        lineCount = wrapText(text, CONTENT_RIGHT - x, lines, 3);
    u32 height = (lineCount - 1) * lineHeight + (large ? gFontLarge->capitalHeight : gFontSmall->capitalHeight);
    u32 y = GAME_CARD_Y + (GAME_CARD_HEIGHT - height) / 2;
    ui_drawText(canvas, x, y, lines[0], large ? gFontLarge : gFontSmall, ui_color(RGB_WHITE), CONTENT_RIGHT);
    y += large ? gFontLarge->capitalHeight - gFontSmall->capitalHeight : 0;
    for (u32 i = 1; i < lineCount; i++)
    {
        y += lineHeight;
        drawSmall(canvas, x, y, lines[i], hasPublisher && i == lineCount - 1 ? RGB_DIM : RGB_WHITE,
            CONTENT_RIGHT);
    }
    return hasTitle;
}

/// @brief Draws a step with its result. A step without a result (\c nullptr) is in progress or waiting.
static void drawStep(u32 step, const char* label, const char* result, const char* symbol, u32 badgeRgb, u32 resultRgb,
    bool waiting)
{
    const ui_canvas_t canvas = gTopCanvas;
    u32 y = STEPS_CARD_Y + 8 + step * STEP_HEIGHT;
    if (result)
    {
        ui_fillRound(canvas, CONTENT_X - 2, y - 1, 11, 11, 5, ui_color(badgeRgb));
        u32 width = ui_getTextWidth(symbol, gFontSmall);
        drawSmall(canvas, CONTENT_X - 2 + (11 - width + 1) / 2, y, symbol, RGB_WHITE);
        drawSmallRight(canvas, CONTENT_RIGHT, y, result, resultRgb);
    }
    else
    {
        ui_fillRound(canvas, CONTENT_X - 2, y - 1, 11, 11, 5, ui_color(waiting ? RGB_DISABLED : RGB_CYAN));
        ui_fillRound(canvas, CONTENT_X, y + 1, 7, 7, 3, ui_color(RGB_CARD));
        if (!waiting)
            drawSmallRight(canvas, CONTENT_RIGHT, y, "...", RGB_CYAN);
    }
    drawSmall(canvas, CONTENT_X + 16, y, label, waiting ? RGB_DISABLED : RGB_WHITE);
}

static const char* getErrorText(u32 error)
{
    switch (error)
    {
        case PARASITE_ERROR_NO_DLDI:            return "No DLDI driver from the launcher";
        case PARASITE_ERROR_SD_CARD:            return "Can't read the SD card";
        case PARASITE_ERROR_REAL_LOADER:        return "Pico Loader not found in /_pico/loader/";
        case PARASITE_ERROR_TRANSPARENT:        return "Turned off by /_pico/parasite-transparent";
        case PARASITE_ERROR_GAME_UNSUPPORTED:   return "Game not supported by the menu";
        case PARASITE_ERROR_NO_SEARCH_FILE:     return "Can't create " CHEAT_SEARCH_FILE_PATH;
        case PARASITE_ERROR_NO_GAME_MEMORY:     return "Not enough memory in this game for cheats: all cheats off";
        case PARASITE_ERROR_OUT_OF_MEMORY:      return "Too many cheats for the menu";
        case PARASITE_ERROR_MENU_FILE:          return "Can't write " CHEAT_MENU_FILE_PATH;
        case PARASITE_ERROR_LOADER_UNSUPPORTED: return "This Pico Loader version is not supported by the menu";
        default:                                return "";
    }
}

/// @brief Draws one or two lines, centered at the bottom of the top screen.
static void drawMessage(const char* const* lines, u32 lineCount, u32 rgb)
{
    u32 y = lineCount == 1 ? MESSAGE_Y + MESSAGE_LINE_HEIGHT / 2 - 1 : MESSAGE_Y;
    for (u32 i = 0; i < lineCount; i++, y += MESSAGE_LINE_HEIGHT)
        drawCentered(gTopCanvas, y, lines[i], gFontSmall, rgb);
}

static void drawTopScreen(const parasite_mailbox_t* box)
{
    const ui_canvas_t canvas = gTopCanvas;
    u32 step = box->step;
    u32 error = box->error;
    ui_fillGradient(canvas, 0, 0, SCREEN_WIDTH, HEADER_HEIGHT - 1, RGB_HEADER_TOP, RGB_HEADER_BOTTOM);
    ui_fillRect(canvas, 0, HEADER_HEIGHT - 1, SCREEN_WIDTH, 1, ui_color(RGB_CYAN));
    ui_fillGradient(canvas, 0, HEADER_HEIGHT, SCREEN_WIDTH, SCREEN_HEIGHT - HEADER_HEIGHT, RGB_BACKGROUND_LIGHT,
        RGB_BACKGROUND_DARK);
    ui_drawText(canvas, 10, 8, "Pico Cheat Menu", gFontLarge, ui_color(RGB_WHITE));
    drawSmallRight(canvas, SCREEN_WIDTH - 10, 10, "By Esentasse", RGB_SIGNATURE);
    bool hasTitle = drawGameCard(box);

    // An error before the cheat menu step stops the parasite. The reason why the cheat menu is off is only shown once
    // the arm9 part has decided, since it may still change.
    bool fatal = isFatal(box);
    drawCard(canvas, STEPS_CARD_Y, STEPS_CARD_HEIGHT);
    static const char* const sLabels[] = { "SD card", "Pico Loader", "Cheat menu" };
    for (u32 i = PARASITE_STEP_SD_CARD; i < PARASITE_STEP_DONE; i++)
    {
        if (i == PARASITE_STEP_CHEAT_MENU && step == PARASITE_STEP_DONE)
        {
            char count[16];
            // Without cheats, the menu still offers the cheat search.
            if (box->cheatCount == 0)
                strcpy(count, "Search only");
            else
                mini_snprintf(count, sizeof(count), box->cheatCount == 1 ? "%u cheat" : "%u cheats", box->cheatCount);
            if (error)
                drawStep(i, sLabels[i], "Off", "!", 0xC08818, RGB_YELLOW, false);
            else
                drawStep(i, sLabels[i], count, UI_SYMBOL_CHECK, RGB_GREEN, RGB_LIGHT_GREEN, false);
        }
        else if (i < step)
            drawStep(i, sLabels[i], "OK", UI_SYMBOL_CHECK, RGB_GREEN, RGB_LIGHT_GREEN, false);
        else if (i == step && fatal)
            drawStep(i, sLabels[i], "Error", UI_SYMBOL_CROSS, RGB_RED, RGB_LIGHT_RED, false);
        else
            drawStep(i, sLabels[i], nullptr, nullptr, 0, 0, i > step);
    }

    const char* lines[2];
    char text[TEXT_BUFFER_SIZE + 2];
    if (fatal || (error != PARASITE_ERROR_NONE && step == PARASITE_STEP_DONE))
    {
        strcpy(text, getErrorText(error));
        drawMessage(lines, wrapText(text, MESSAGE_WIDTH, lines, 2), fatal ? RGB_LIGHT_RED : RGB_YELLOW);
    }
    else if (hasTitle)
    {
        // The file name tells apart different versions of a game.
        getFileName(((const pload_header7_t*)box->launcherHeader)->loadParams.romPath, text);
        drawMessage(lines, wrapText(text, MESSAGE_WIDTH, lines, 2), RGB_DIM);
    }
}

/// @brief Draws the background of the bottom screen with the commit of the build and the version of the parasite.
static void drawBottomBackground()
{
    const ui_canvas_t canvas = gBottomCanvas;
    ui_fillGradient(canvas, 0, 0, SCREEN_WIDTH, FOOTER_Y, RGB_BACKGROUND_DARK, RGB_BACKGROUND_LIGHT);
    ui_fillRect(canvas, 0, FOOTER_Y, SCREEN_WIDTH, 1, ui_color(RGB_CARD_BORDER));
    ui_fillRect(canvas, 0, FOOTER_Y + 1, SCREEN_WIDTH, SCREEN_HEIGHT - FOOTER_Y - 1, ui_color(RGB_CARD));
    u32 x = drawSmall(canvas, 10, FOOTER_Y + 6, "Commit ", RGB_DIM);
    drawSmall(canvas, x, FOOTER_Y + 6, PARASITE_COMMIT, RGB_WHITE);
    drawSmallRight(canvas, SCREEN_WIDTH - 10, FOOTER_Y + 6, PARASITE_VERSION, RGB_WHITE);
    drawSmallRight(canvas, SCREEN_WIDTH - 10 - ui_getTextWidth(PARASITE_VERSION, gFontSmall), FOOTER_Y + 6, "Version ",
        RGB_DIM);
}

/// @brief Draws one of the two modes. A mode that is not available for the game, or not known yet, is dark.
static void drawMode(u32 x, const char* name, bool selected, bool available)
{
    const ui_canvas_t canvas = gBottomCanvas;
    const u32 y = MODE_CARD_Y + OPTION_VALUE_Y;
    const u32 width = (CONTENT_RIGHT - CONTENT_X) / 2;
    if (selected)
        ui_fillRound(canvas, x + 2, y - 3, width - 4, 13, 5, ui_color(RGB_ACCENT));
    u32 textX = x + (width - ui_getTextWidth(name, gFontSmall)) / 2;
    drawSmall(canvas, textX, y, name, selected ? RGB_WHITE : (available ? RGB_TEXT : RGB_DISABLED));
}

static void drawModeCard(const parasite_mailbox_t* box)
{
    const ui_canvas_t canvas = gBottomCanvas;
    drawCard(canvas, MODE_CARD_Y, OPTION_CARD_HEIGHT);
    drawSmall(canvas, CONTENT_X, MODE_CARD_Y + OPTION_TITLE_Y, "Start the game in", RGB_TEXT);
    ui_fillRound(canvas, CONTENT_X, MODE_CARD_Y + OPTION_VALUE_Y - 5, CONTENT_RIGHT - CONTENT_X, 17, 7,
        ui_color(RGB_WELL));
    // Like the real Pico Loader: DSi mode if the console runs in DSi mode and the game supports it. A game that supports
    // both modes can be set to DS mode.
    bool known = box->step > PARASITE_STEP_SD_CARD;
    bool canSelect = known && dsMode_canSelect(box);
    bool dsiMode = dsMode_isConsoleInDsiMode() && (box->romUnitCode & NDS_HEADER_UNIT_CODE_SUPPORTS_DSI_MODE) &&
        !(canSelect && box->startInDsMode);
    if (canSelect)
    {
        drawKeyHint(canvas, CONTENT_RIGHT, MODE_CARD_Y + OPTION_TITLE_Y, "", UI_SYMBOL_LEFT " " UI_SYMBOL_RIGHT,
            " Change");
        const u32 valueTop = MODE_CARD_Y + OPTION_VALUE_Y - 7;
        const u32 bottom = MODE_CARD_Y + OPTION_CARD_HEIGHT;
        sTouchAreas.Add(CARD_X, MODE_CARD_Y, CARD_X + CARD_WIDTH, valueTop, TOUCH_CHANGE_MODE);
        sTouchAreas.Add(CARD_X, valueTop, SCREEN_WIDTH / 2, bottom, TOUCH_SET_MODE, true);
        sTouchAreas.Add(SCREEN_WIDTH / 2, valueTop, CARD_X + CARD_WIDTH, bottom, TOUCH_SET_MODE, false);
    }
    drawMode(CONTENT_X, "DS mode", known && !dsiMode, canSelect);
    drawMode(SCREEN_WIDTH / 2, "DSi mode", known && dsiMode, canSelect);
}

static void drawHotkeyCard(const parasite_mailbox_t* box)
{
    const ui_canvas_t canvas = gBottomCanvas;
    drawCard(canvas, HOTKEY_CARD_Y, OPTION_CARD_HEIGHT);
    drawSmall(canvas, CONTENT_X, HOTKEY_CARD_Y + OPTION_TITLE_Y, "In-game menu", RGB_TEXT);
    if (box->step == PARASITE_STEP_DONE && !box->installCheatMenu)
    {
        drawSmall(canvas, CONTENT_X, HOTKEY_CARD_Y + OPTION_VALUE_Y, "Not available", RGB_DIM);
        return;
    }
    // The arm7 part loads the saved combination before the cheat menu step; until then box->hotkey is the default.
    if (box->step >= PARASITE_STEP_CHEAT_MENU)
    {
        drawKeyHint(canvas, CONTENT_RIGHT, HOTKEY_CARD_Y + OPTION_TITLE_Y, "", "X", " Change");
        drawHotkey(canvas, HOTKEY_CARD_Y + OPTION_VALUE_Y, box->hotkey);
        sTouchAreas.Add(CARD_X, HOTKEY_CARD_Y, CARD_X + CARD_WIDTH, HOTKEY_CARD_Y + OPTION_CARD_HEIGHT,
            TOUCH_OPEN_EDITOR);
    }
}

static const char* getDnsServerName(u32 server)
{
    static const char* const sNames[DNS_SERVER_COUNT] =
    {
        "Kaeru WFC", "Wiimmfi", "AltWFC", "WiiLink WFC", "Custom", "Console settings"
    };
    return sNames[server];
}

/// @brief Writes the address of a server as text.
static void getDnsAddressText(const parasite_mailbox_t* box, u32 server, char* text, u32 size)
{
    u32 address = dnsServer_getAddress(server, box->dnsCustomAddress);
    if (server == DNS_SERVER_CONSOLE)
        strcpy(text, "Not changed");
    else
    {
        mini_snprintf(text, size, "%u.%u.%u.%u", address & 0xFF, (address >> 8) & 0xFF, (address >> 16) & 0xFF,
            address >> 24);
    }
}

static void drawDnsCard(const parasite_mailbox_t* box)
{
    const ui_canvas_t canvas = gBottomCanvas;
    drawCard(canvas, DNS_CARD_Y, OPTION_CARD_HEIGHT);
    drawSmall(canvas, CONTENT_X, DNS_CARD_Y + OPTION_TITLE_Y, "DNS server", RGB_TEXT);
    // The game gets the DNS server through the cheat list.
    if (box->step == PARASITE_STEP_DONE && !box->installCheatMenu)
    {
        drawSmall(canvas, CONTENT_X, DNS_CARD_Y + OPTION_VALUE_Y, "Not available", RGB_DIM);
        return;
    }
    // The arm7 part loads the last choice before the cheat menu step.
    if (box->step < PARASITE_STEP_CHEAT_MENU)
        return;
    drawKeyHint(canvas, CONTENT_RIGHT, DNS_CARD_Y + OPTION_TITLE_Y, "", "Y", " Change");
    sTouchAreas.Add(CARD_X, DNS_CARD_Y, CARD_X + CARD_WIDTH, DNS_CARD_Y + OPTION_CARD_HEIGHT, TOUCH_HOLD_KEYS,
        DnsEditor::KEY_Y);
    const u32 y = DNS_CARD_Y + OPTION_VALUE_Y;
    u32 server = box->dnsServer;
    drawSmall(canvas, CONTENT_X, y, getDnsServerName(server),
        server == DNS_SERVER_DEFAULT ? RGB_LIGHT_GREEN : RGB_WHITE);
    if (box->wifiConnectionCount == 0)
    {
        drawSmallRight(canvas, CONTENT_RIGHT, y, "No Wi-Fi connection", RGB_YELLOW);
        return;
    }
    char address[16];
    getDnsAddressText(box, server, address, sizeof(address));
    drawSmallRight(canvas, CONTENT_RIGHT, y, address, RGB_DIM);
}

/// @brief Draws the digits of the custom address so that they end at \p right. The selected digit is yellow.
static void drawDnsDigits(u32 right, u32 y)
{
    const ui_canvas_t canvas = gBottomCanvas;
    const u32 digitWidth = ui_getTextWidth("0", gFontSmall);
    const u32 dotWidth = ui_getTextWidth(".", gFontSmall);
    u32 x = right - DnsEditor::DIGIT_COUNT * digitWidth - (DnsEditor::NUMBER_COUNT - 1) * dotWidth;
    ui_fillRound(canvas, x - 5, y - 4, right - x + 10, 15, 5, ui_color(RGB_WELL));
    for (u32 i = 0; i < DnsEditor::DIGIT_COUNT; i++)
    {
        if (i != 0 && i % DnsEditor::DIGITS_PER_NUMBER == 0)
            x = drawSmall(canvas, x, y, ".", RGB_DIM);
        const char digit[2] = { (char)('0' + sDnsEditor.GetDigit(i)), 0 };
        drawSmall(canvas, x + (digitWidth - ui_getTextWidth(digit, gFontSmall)) / 2, y, digit,
            i == sDnsEditor.position ? RGB_YELLOW : RGB_WHITE);
        sTouchAreas.Add(x, y - DNS_LIST_TEXT_Y - 3, x + digitWidth, y + DNS_LIST_ROW_HEIGHT - DNS_LIST_TEXT_Y + 3,
            TOUCH_DNS_DIGIT, i);
        x += digitWidth;
    }
}

static void drawDnsList(const parasite_mailbox_t* box)
{
    const ui_canvas_t canvas = gBottomCanvas;
    bool editing = sDnsEditor.state == DnsEditor::EDIT;
    ui_drawText(canvas, CARD_X + 4, 10, "DNS server", gFontLarge, ui_color(RGB_WHITE));
    if (sDnsEditor.invalid)
        drawSmallRight(canvas, CONTENT_RIGHT, 12, "Not a valid address", RGB_LIGHT_RED);
    else if (box->wifiConnectionCount == 0)
        drawSmallRight(canvas, CONTENT_RIGHT, 12, "No Wi-Fi connection", RGB_YELLOW);

    drawCard(canvas, DNS_LIST_Y, DNS_LIST_HEIGHT);
    u32 rowY = DNS_LIST_Y + 3;
    for (u32 i = 0; i < DNS_SERVER_COUNT; i++)
    {
        // The recommended server is green.
        bool recommended = i == DNS_SERVER_DEFAULT;
        bool selected = i == sDnsEditor.cursor;
        u32 rowHeight = recommended ? DNS_LIST_DEFAULT_HEIGHT : DNS_LIST_ROW_HEIGHT;
        u32 y = rowY + DNS_LIST_TEXT_Y;
        if (selected)
        {
            ui_fillRound(canvas, CARD_X + 3, rowY, CARD_WIDTH - 6, rowHeight, 5,
                ui_color(recommended ? RGB_GREEN : RGB_ACCENT));
        }
        if (!editing)
            sTouchAreas.Add(CARD_X, rowY, CARD_X + CARD_WIDTH, rowY + rowHeight, TOUCH_DNS_SERVER, i);
        rowY += rowHeight;
        if (i == box->dnsServer)
            drawSmall(canvas, CONTENT_X, y, UI_SYMBOL_CHECK, selected ? RGB_WHITE : RGB_LIGHT_GREEN);
        drawSmall(canvas, DNS_LIST_NAME_X, y, getDnsServerName(i),
            recommended && !selected ? RGB_LIGHT_GREEN : RGB_WHITE);
        if (recommended)
            drawSmall(canvas, DNS_LIST_NAME_X, y + 11, "Recommended", selected ? RGB_WHITE : RGB_GREEN);
        if (i == DNS_SERVER_CUSTOM && editing)
        {
            drawDnsDigits(CONTENT_RIGHT - 3, y);
            continue;
        }
        char address[16];
        getDnsAddressText(box, i, address, sizeof(address));
        drawSmallRight(canvas, CONTENT_RIGHT, y, address, selected ? RGB_WHITE : RGB_DIM);
    }

    u32 x = CARD_X + 2;
    if (editing)
    {
        x = drawKeyHelp(canvas, x, DNS_HELP_Y, UI_SYMBOL_LEFT " " UI_SYMBOL_RIGHT, "Digit", CHEAT_MENU_KEY_LEFT,
            CHEAT_MENU_KEY_RIGHT);
        x = drawKeyHelp(canvas, x, DNS_HELP_Y, UI_SYMBOL_UP " " UI_SYMBOL_DOWN, "Change", CHEAT_MENU_KEY_UP,
            CHEAT_MENU_KEY_DOWN);
        x = drawKeyHelp(canvas, x, DNS_HELP_Y, "A", "OK", CHEAT_MENU_KEY_A);
    }
    else
    {
        x = drawKeyHelp(canvas, x, DNS_HELP_Y, UI_SYMBOL_UP " " UI_SYMBOL_DOWN, "Move", CHEAT_MENU_KEY_UP,
            CHEAT_MENU_KEY_DOWN);
        bool canEdit = sDnsEditor.cursor == DNS_SERVER_CUSTOM;
        x = drawKeyHelp(canvas, x, DNS_HELP_Y, "A", canEdit ? "Edit" : "Select", CHEAT_MENU_KEY_A);
        // The help for B stays in place when the text for A changes.
        if (canEdit)
            x += ui_getTextWidth("Select", gFontSmall) - ui_getTextWidth("Edit", gFontSmall);
    }
    drawKeyHelp(canvas, x, DNS_HELP_Y, "B", "Back", CHEAT_MENU_KEY_B);
}

/// @brief Adds a line of the help of the hotkey editor to the parts of the screen that can be touched.
static void addHelpArea(u32 y, TouchAction action)
{
    sTouchAreas.Add(0, y - 5, SCREEN_WIDTH, y - 5 + EDITOR_HELP_HEIGHT, action);
}

static void drawHotkeyEditor()
{
    const ui_canvas_t canvas = gBottomCanvas;
    ui_drawText(canvas, CARD_X + 4, 11, "Change menu hotkey", gFontLarge, ui_color(RGB_WHITE));
    drawCard(canvas, EDITOR_CARD_Y, 48);
    drawSmall(canvas, CONTENT_X, EDITOR_CARD_Y + 9, "New combination", RGB_TEXT);
    if (sEditor.candidate)
        drawHotkey(canvas, EDITOR_CARD_Y + 28, sEditor.candidate);
    else
        drawSmall(canvas, CONTENT_X, EDITOR_CARD_Y + 28, "...", RGB_DIM);

    bool canSave = false;
    const char* message = "Press a button to add or remove it";
    u32 messageRgb = RGB_TEXT;
    switch (sEditor.state)
    {
        case HotkeyEditor::CAPTURE:
        case HotkeyEditor::FAILED:
            canSave = cheatMenuHotkey_isValid(sEditor.candidate);
            if (sEditor.state == HotkeyEditor::FAILED)
            {
                message = "Can't save to SD: old hotkey still active";
                messageRgb = RGB_LIGHT_RED;
            }
            else if (sEditor.candidate && !canSave)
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
    drawCentered(canvas, EDITOR_MESSAGE_Y, message, gFontSmall, messageRgb);
    if (sEditor.state == HotkeyEditor::SAVING || sEditor.state == HotkeyEditor::CLOSING)
        return;

    const u32 textX = 64;
    u32 y = EDITOR_HELP_Y;
    if (sEditor.state == HotkeyEditor::SAVED)
    {
        drawKey(canvas, CONTENT_X, y, "A");
        drawSmall(canvas, textX, y, "Continue", RGB_WHITE);
        addHelpArea(y, TOUCH_EDITOR_EXIT);
    }
    else if (canSave)
    {
        drawKey(canvas, CONTENT_X, y, "Start");
        drawSmall(canvas, textX, y, "Hold 1 second: save to SD", RGB_WHITE);
        addHelpArea(y, TOUCH_EDITOR_SAVE);
    }
    y += EDITOR_HELP_HEIGHT;
    // After a save there is nothing left to cancel.
    if (sEditor.state != HotkeyEditor::SAVED)
    {
        drawKey(canvas, CONTENT_X, y, "X");
        drawSmall(canvas, textX, y, "Press: exit without saving", RGB_WHITE);
        addHelpArea(y, TOUCH_EDITOR_EXIT);
    }
    y += EDITOR_HELP_HEIGHT;
    drawKey(canvas, CONTENT_X, y, "X");
    addHelpArea(y, TOUCH_EDITOR_RESET);
    if (sEditor.ResetSeconds())
    {
        char countdown[32];
        mini_snprintf(countdown, sizeof(countdown), "Reset to default in %u...", sEditor.ResetSeconds());
        drawSmall(canvas, textX, y, countdown, RGB_YELLOW);
    }
    else
    {
        drawSmall(canvas, textX, y, "Hold 5 seconds: reset to default", RGB_TEXT);
    }
}

static void drawBottomScreen(const parasite_mailbox_t* box)
{
    drawBottomBackground();
    sTouchAreas.Clear();
    if (isEditorVisible())
    {
        drawHotkeyEditor();
    }
    else if (isDnsListVisible())
    {
        drawDnsList(box);
    }
    else if (isFatal(box))
    {
        drawCentered(gBottomCanvas, 74, "The game can't start", gFontLarge, RGB_WHITE);
        drawCentered(gBottomCanvas, 94, "The top screen shows the reason", gFontSmall, RGB_TEXT);
    }
    else
    {
        drawModeCard(box);
        drawHotkeyCard(box);
        drawDnsCard(box);
        if (box->step == PARASITE_STEP_DONE)
        {
            const u32 bottom = START_BAR_Y + START_BAR_HEIGHT;
            sTouchAreas.Add(CARD_X, START_BAR_Y, PAUSE_X, bottom, TOUCH_HOLD_KEYS, CHEAT_MENU_KEY_A);
            sTouchAreas.Add(PAUSE_X, START_BAR_Y, CARD_X + CARD_WIDTH, bottom, TOUCH_PAUSE);
        }
    }
}

/// @brief Draws the bar that starts the game: the progress of the parasite, then the time left. Returns false if the
///        bar did not change.
static bool drawStartBar(const parasite_mailbox_t* box, bool redraw)
{
    const ui_canvas_t canvas = gBottomCanvas;
    u32 step = box->step;
    bool done = step == PARASITE_STEP_DONE && sCountdownTotal != 0;
    bool paused = done && sPaused;
    u32 seconds = (sCountdown + STATUS_SCREEN_FRAMES_PER_SECOND - 1) / STATUS_SCREEN_FRAMES_PER_SECOND;
    u32 width = done ? CARD_WIDTH * sCountdown / sCountdownTotal : CARD_WIDTH * step / PARASITE_STEP_DONE;
    u32 state = width | (seconds << 16) | (done << 24) | (paused << 25);
    if (state == sBarState && !redraw)
        return false;
    sBarState = state;

    ui_fillRound(canvas, CARD_X, START_BAR_Y, CARD_WIDTH, START_BAR_HEIGHT, 9, ui_color(RGB_CARD));
    if (width != 0)
    {
        ui_fillRound(canvas, CARD_X, START_BAR_Y, CARD_WIDTH, START_BAR_HEIGHT, 9,
            ui_color(paused ? RGB_DISABLED : RGB_ACCENT), CARD_X + width);
    }
    const u32 textY = START_BAR_Y + (START_BAR_HEIGHT - gFontSmall->capitalHeight) / 2;
    if (!done)
    {
        drawCentered(canvas, textY, "Preparing the game...", gFontSmall, RGB_WHITE);
        return true;
    }
    u32 x = drawKey(canvas, CONTENT_X, textY, "A");
    char text[16];
    mini_snprintf(text, sizeof(text), "%u", seconds);
    ui_drawText(canvas, x + 7, textY - 2, "Start", gFontLarge, ui_color(RGB_WHITE));
    ui_drawText(canvas, (SCREEN_WIDTH - ui_getTextWidth(text, gFontLarge)) / 2, textY - 2, text, gFontLarge,
        ui_color(RGB_WHITE));
    // A short press of X opens the hotkey editor.
    const char* holdText = paused ? "" : "Hold ";
    const char* pauseText = paused ? " Paused" : " Pause";
    x = CONTENT_RIGHT - ui_getTextWidth(holdText, gFontSmall) - getKeyWidth("X") -
        ui_getTextWidth(pauseText, gFontSmall);
    x = drawSmall(canvas, x, textY, holdText, RGB_WHITE);
    x = drawKey(canvas, x, textY, "X");
    drawSmall(canvas, x, textY, pauseText, RGB_WHITE);
    return true;
}

/// @brief Draws how long Start or X have been held in the hotkey editor. Returns false if the bar did not change.
static bool drawEditorBar(bool redraw)
{
    const ui_canvas_t canvas = gBottomCanvas;
    u32 width = 0;
    u32 rgb = RGB_GREEN;
    if (sEditor.ResetSeconds())
    {
        width = CARD_WIDTH * sEditor.framesX / HotkeyEditor::RESET_HOLD_FRAMES;
        rgb = RGB_ACCENT;
    }
    else if (sEditor.startFrames && cheatMenuHotkey_isValid(sEditor.candidate))
    {
        width = CARD_WIDTH * sEditor.startFrames / HotkeyEditor::SAVE_HOLD_FRAMES;
    }
    u32 state = width | (1 << 31);
    if (state == sBarState && !redraw)
        return false;
    sBarState = state;
    ui_fillRound(canvas, CARD_X, EDITOR_BAR_Y, CARD_WIDTH, EDITOR_BAR_HEIGHT, 2, ui_color(RGB_CARD));
    if (width != 0)
        ui_fillRound(canvas, CARD_X, EDITOR_BAR_Y, CARD_WIDTH, EDITOR_BAR_HEIGHT, 2, ui_color(rgb), CARD_X + width);
    return true;
}

/// @brief Draws what changed since the last call and copies it to the screens.
static void draw(const parasite_mailbox_t* box)
{
    TopState top = { box->step, box->error, box->bannerLoaded };
    BottomState bottom = { box->step, isFatal(box), box->hotkey, box->startInDsMode, sEditor.state, sEditor.candidate,
        sEditor.ResetSeconds(), box->dnsServer, box->dnsCustomAddress, sDnsEditor.state,
        sDnsEditor.cursor, { }, sDnsEditor.position, sDnsEditor.invalid };
    memcpy(bottom.dnsNumbers, sDnsEditor.numbers, sizeof(bottom.dnsNumbers));
    bool drawTop = !sScreensOn || memcmp(&top, &sTopState, sizeof(top)) != 0;
    bool drawBottom = !sScreensOn || memcmp(&bottom, &sBottomState, sizeof(bottom)) != 0;
    if (drawTop)
    {
        sTopState = top;
        drawTopScreen(box);
    }
    if (drawBottom)
    {
        sBottomState = bottom;
        drawBottomScreen(box);
    }
    u32 barY = START_BAR_Y;
    u32 barHeight = START_BAR_HEIGHT;
    bool drawBar = false;
    if (isEditorVisible())
    {
        barY = EDITOR_BAR_Y;
        barHeight = EDITOR_BAR_HEIGHT;
        drawBar = drawEditorBar(drawBottom);
    }
    else if (!isDnsListVisible() && !isFatal(box))
    {
        drawBar = drawStartBar(box, drawBottom);
    }

    if (!sScreensOn)
    {
        ui_showScreens();
        sScreensOn = true;
        return;
    }
    if (drawTop)
        ui_present(gTopCanvas);
    if (drawBottom)
        ui_present(gBottomCanvas);
    else if (drawBar)
        ui_present(gBottomCanvas, barY, barY + barHeight);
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

bool statusScreen_editorActive()
{
    return sEditor.state != HotkeyEditor::IDLE || sDnsEditor.state != DnsEditor::IDLE;
}

void statusScreen_setCountdown(u32 remaining, u32 total)
{
    sCountdown = remaining;
    sCountdownTotal = total;
}

bool statusScreen_startRequested()
{
    return sStartRequested;
}

bool statusScreen_isPaused()
{
    return sPaused;
}

/// @brief Does what the area does that the pen touched in this frame.
static void handleTouch(parasite_mailbox_t* box, const TouchArea& area)
{
    switch (area.action)
    {
        case TOUCH_HOLD_KEYS:
            sTouchKeys = area.value;
            break;
        case TOUCH_SET_MODE:
            box->startInDsMode = area.value;
            break;
        case TOUCH_CHANGE_MODE:
            box->startInDsMode = !box->startInDsMode;
            break;
        case TOUCH_OPEN_EDITOR:
            sEditor.requested = true;
            break;
        case TOUCH_PAUSE:
            sPaused = !sPaused;
            break;
        case TOUCH_DNS_SERVER:
            sDnsEditor.cursor = area.value;
            sTouchKeys = CHEAT_MENU_KEY_A;
            break;
        case TOUCH_DNS_DIGIT:
            if (sDnsEditor.position == area.value)
                sTouchKeys = CHEAT_MENU_KEY_UP;
            else
                sDnsEditor.position = area.value;
            break;
        case TOUCH_EDITOR_SAVE:
            sEditor.Save(box);
            break;
        case TOUCH_EDITOR_EXIT:
            sEditor.Close();
            break;
        case TOUCH_EDITOR_RESET:
            sEditor.Reset(box);
            break;
    }
}

/// @brief Handles the touch screen and the buttons.
static void handleInput(parasite_mailbox_t* box)
{
    // What the pen touches is what was drawn in the previous frame.
    touch_updateInput(&sTouch, box->touchState);
    if (!sTouch.down)
        sTouchKeys = 0;
    const TouchArea* area = sTouch.pressed ? sTouchAreas.Find(sTouch.x, sTouch.y) : nullptr;
    if (area)
        handleTouch(box, *area);

    // X stops the countdown while it is held, also if it was stopped with the touch screen before. In the hotkey
    // editor, X leaves the editor instead.
    static u32 sHeldX;
    u32 heldX = sEditor.state == HotkeyEditor::IDLE ? box->heldKeysXY & PARASITE_KEY_X : 0;
    if (heldX || sHeldX)
        sPaused = heldX != 0;
    sHeldX = heldX;

    u32 keys = ~REG_KEYINPUT & CHEAT_MENU_KEY_MASK;
    // Only one of the editors can be open. In the hotkey editor, the buttons are what is edited, so the pen does not
    // hold any.
    if (sDnsEditor.state == DnsEditor::IDLE)
        sEditor.Update(keys, box);
    else
        sEditor.IgnoreX(box);
    keys |= sTouchKeys;
    if (sEditor.state == HotkeyEditor::IDLE)
        sDnsEditor.Update(keys, box->step == PARASITE_STEP_DONE && box->installCheatMenu, box);
    // A starts the game only if it was pressed on this screen: the launcher starts the game with A, and A also
    // closes the editors.
    if (statusScreen_editorActive())
        sStartReleased = false;
    else if (!(keys & CHEAT_MENU_KEY_A))
        sStartReleased = true;
    else if (sStartReleased && box->step == PARASITE_STEP_DONE)
        sStartRequested = true;
    // Left or Right changes the mode of a game that supports both, once the arm7 part has loaded the last choice.
    u32 modeKeys = keys & (CHEAT_MENU_KEY_LEFT | CHEAT_MENU_KEY_RIGHT);
    if (statusScreen_editorActive())
        sModeKeysReleased = false;
    else if (!modeKeys)
        sModeKeysReleased = true;
    else if (sModeKeysReleased && keys == modeKeys && box->step > PARASITE_STEP_SD_CARD && !isFatal(box) &&
        dsMode_canSelect(box))
    {
        sModeKeysReleased = false;
        box->startInDsMode = !box->startInDsMode;
    }
}

void statusScreen_update(parasite_mailbox_t* box)
{
    while (REG_VCOUNT == 192);
    while (REG_VCOUNT != 192);
    if (!sShown)
        return;
    handleInput(box);
    draw(box);
}
