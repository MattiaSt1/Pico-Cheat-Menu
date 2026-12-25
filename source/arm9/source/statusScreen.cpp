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
#define ICON_X                  (CARD_X + 12)
#define ICON_Y                  (GAME_CARD_Y + (GAME_CARD_HEIGHT - 32) / 2)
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
#define OPTION_TITLE_Y          7
#define OPTION_VALUE_Y          24
#define START_BAR_Y             137
#define START_BAR_HEIGHT        28
#define FOOTER_Y                173
#define KEY_HEIGHT              14
#define ARROW_KEY_GAP           4 // between the two buttons that change the mode
#define START_BAR_RADIUS        9
#define PAUSE_RIGHT             101 // the end of the part of the start bar that stops the countdown
#define START_LEFT              (SCREEN_WIDTH - PAUSE_RIGHT)

// The hotkey editor, on the bottom screen.
#define EDITOR_CARD_Y           32
#define EDITOR_MESSAGE_Y        90
#define EDITOR_HELP_Y           109
#define EDITOR_HELP_HEIGHT      18
#define EDITOR_BAR_Y            164
#define EDITOR_BAR_HEIGHT       5

// The list of DNS servers, on the bottom screen.
#define DNS_LIST_Y              27
#define DNS_LIST_ROW_HEIGHT     20
#define DNS_LIST_HEIGHT         (DNS_SERVER_COUNT * DNS_LIST_ROW_HEIGHT + 6)
#define DNS_LIST_NAME_X         34
#define DNS_LIST_TEXT_Y         6
#define DNS_HELP_Y              159
#define DNS_HELP_TOUCH_TOP      9 // above and below the text
#define DNS_HELP_TOUCH_BOTTOM   16

/// @brief Shortest time in frames that a part of the screen looks pressed. A shorter tap acts after this time.
#define PRESSED_FRAMES          6

// The halves of a button that are pressed with the pen (\see drawKey).
#define KEY_LEFT_HALF           (1 << 0)
#define KEY_RIGHT_HALF          (1 << 1)
#define KEY_WHOLE               (KEY_LEFT_HALF | KEY_RIGHT_HALF)

/// @brief Longest text that is copied from the rom or from its path, with the 0 at the end.
#define TEXT_BUFFER_SIZE        128

/// @brief The options of the status screen, from the top to the bottom. Up and Down select one, and A uses it. Left and
///        Right move between the last one and the one next to it.
enum
{
    OPTION_MODE,
    OPTION_HOTKEY,
    OPTION_DNS,
    OPTION_START,
    OPTION_ROW_COUNT,
    OPTION_PAUSE = OPTION_ROW_COUNT ///< At the left of OPTION_START.
};

static u32 sShown;
static u32 sScreensOn;
static HotkeyEditor sEditor;
static DnsEditor sDnsEditor;
static u32 sCountdown;
static u32 sCountdownTotal;
static u32 sOption = OPTION_START;
static u32 sRestartsCountdown;
static u32 sStartRequested;
/// @brief Whether A was released since the screen was shown, an editor closed or it was last used.
static u32 sSelectReleased;
/// @brief The buttons of the previous frame. A button that is still held from the launcher does not count as pressed.
static u32 sPreviousKeys = CHEAT_MENU_KEY_MASK;
static KeyRepeat sKeyRepeat;
/// @brief Whether the countdown was stopped.
static u32 sPaused;
static touch_input_t sTouch;
static TouchAreas sTouchAreas;
/// @brief The buttons that the pen holds.
static u32 sTouchKeys;

/// @brief Whether the pen went down on this screen. A pen that is still down from another one does nothing.
static u32 sPenActive;
/// @brief Whether the pen went down on something that it holds (\see TOUCH_PRESS_KEYS). It then keeps holding it.
static u32 sPenHolds;

/// @brief The part of the bottom screen that the pen presses. It is drawn in another color.
struct PressedArea
{
    TouchAction action; ///< TOUCH_NONE if the pen does not press anything.
    u32 value;
    u32 frames;         ///< Frames since the pen came to this part.
};
static PressedArea sPressed;

/// @brief The animation of the icon: the entry that is shown, the frames that it was shown for and the entry that was
///        last drawn.
static u32 sIconIndex;
static u32 sIconFrames;
static u32 sIconEntry;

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
    u32 option;
    u32 pressedAction;
    u32 pressedValue;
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

/// @brief Returns whether the pen presses the part of the screen with the given action and value.
static bool isPressed(TouchAction action, u32 value = 0)
{
    return sPressed.action == action && sPressed.value == value;
}

/// @brief Returns whether an option can be used, for this game and at this step.
static bool isOptionAvailable(const parasite_mailbox_t* box, u32 option)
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

static u32 drawSmall(ui_canvas_t canvas, u32 x, u32 y, const char* text, u32 rgb, u32 right = SCREEN_WIDTH)
{
    return ui_drawText(canvas, x, y, text, gFontSmall, ui_color(rgb), right);
}

static void drawSmallRight(ui_canvas_t canvas, u32 right, u32 y, const char* text, u32 rgb)
{
    drawSmall(canvas, right - ui_getTextWidth(text, gFontSmall), y, text, rgb);
}

/// @brief Returns where text starts whose visible part is in the middle of \p width pixels from \p x on.
static u32 getCenteredX(u32 x, u32 width, const char* text, const ui_font_t* font)
{
    return (3 * (2 * x + width) - ui_getTextMiddle(text, font) + 3) / 6;
}

static void drawCentered(ui_canvas_t canvas, u32 y, const char* text, const ui_font_t* font, u32 rgb)
{
    u32 x = ui_getTextWidth(text, font) < CARD_WIDTH ? getCenteredX(CARD_X, CARD_WIDTH, text, font) : CARD_X;
    ui_drawText(canvas, x, y, text, font, ui_color(rgb), CARD_X + CARD_WIDTH);
}

static void drawPanel(ui_canvas_t canvas, u32 x, u32 y, u32 width, u32 height, u32 radius, u32 borderRgb, u32 rgb)
{
    ui_fillRound(canvas, x, y, width, height, radius, ui_color(borderRgb));
    ui_fillRound(canvas, x + 1, y + 1, width - 2, height - 2, radius - 1, ui_color(rgb));
}

/// @brief Draws the background of something that the pen presses.
static void drawPressed(ui_canvas_t canvas, u32 x, u32 y, u32 width, u32 height, u32 radius)
{
    drawPanel(canvas, x, y, width, height, radius, RGB_CYAN, RGB_PRESSED);
}

static void drawCard(ui_canvas_t canvas, u32 y, u32 height, bool pressed = false, bool selected = false)
{
    if (pressed)
        drawPressed(canvas, CARD_X, y, CARD_WIDTH, height, CARD_RADIUS);
    else if (selected)
        drawPanel(canvas, CARD_X, y, CARD_WIDTH, height, CARD_RADIUS, RGB_CYAN, RGB_CARD_SELECTED);
    else
        drawPanel(canvas, CARD_X, y, CARD_WIDTH, height, CARD_RADIUS, RGB_CARD_BORDER, RGB_CARD);
}

/// @brief Returns the width of a button of the console. Buttons with a single letter are round.
static u32 getKeyWidth(const char* name)
{
    u32 width = name[1] == 0 ? KEY_HEIGHT : ui_getTextWidth(name, gFontSmall) + 8;
    // The name can only be drawn at a whole pixel. With this width, that is the middle of the button, up to a sixth of
    // a pixel.
    u32 rest = (3 * width - ui_getTextMiddle(name, gFontSmall)) % 6;
    return rest >= 2 && rest <= 4 ? width + 1 : width;
}

/// @brief Draws a button of the console, with its name at the height of text at \p y. The halves in
///        \p pressedHalves are drawn as pressed (\see KEY_WHOLE). Returns the x position after the button.
static u32 drawKey(ui_canvas_t canvas, u32 x, u32 y, const char* name, u32 pressedHalves = 0, u32 rgb = RGB_KEY)
{
    u32 width = getKeyWidth(name);
    if (pressedHalves)
        y++;
    else
        ui_fillRound(canvas, x, y - 2, width, KEY_HEIGHT, 7, ui_color(RGB_KEY_EDGE));
    u32 leftRgb = pressedHalves & KEY_LEFT_HALF ? RGB_CYAN : rgb;
    u32 rightRgb = pressedHalves & KEY_RIGHT_HALF ? RGB_CYAN : rgb;
    ui_fillRound(canvas, x, y - 3, width, KEY_HEIGHT, 7, ui_color(rightRgb));
    if (leftRgb != rightRgb)
        ui_fillRound(canvas, x, y - 3, width, KEY_HEIGHT, 7, ui_color(leftRgb), x + width / 2);
    drawSmall(canvas, getCenteredX(x, width, name, gFontSmall), y, name, RGB_KEY_TEXT);
    return x + width;
}

/// @brief Returns the color of the less important texts on the card of an option.
static u32 getCardTextRgb(u32 option, bool pressed)
{
    return pressed ? RGB_WHITE : (sOption == option ? RGB_TEXT : RGB_DIM);
}

/// @brief Returns the color of a button that only does something while the given option is selected.
static u32 getSelectionKeyRgb(u32 option)
{
    return sOption == option ? RGB_KEY : RGB_KEY_EDGE;
}

/// @brief Draws the button that changes an option at the right end of its card.
static void drawChangeHint(ui_canvas_t canvas, u32 cardY, const char* key, bool pressed, u32 textRgb)
{
    const char* text = " Change";
    const u32 y = cardY + OPTION_TITLE_Y;
    u32 x = CONTENT_RIGHT - getKeyWidth(key) - ui_getTextWidth(text, gFontSmall);
    x = drawKey(canvas, x, y, key, pressed ? KEY_WHOLE : 0);
    drawSmall(canvas, x, y, text, textRgb);
}

/// @brief Draws a button and what it does. Touching them presses the button \p key. A button with two directions is
///        held instead: \p key, or \p secondKey if the right half is touched. Returns the x position for the next
///        button.
static u32 drawKeyHelp(ui_canvas_t canvas, u32 x, u32 y, const char* name, const char* text, u32 key, u32 secondKey = 0)
{
    const u32 left = x - 3;
    const u32 top = y - DNS_HELP_TOUCH_TOP;
    const u32 bottom = y + DNS_HELP_TOUCH_BOTTOM;
    const u32 middle = x + getKeyWidth(name) / 2;
    u32 pressedHalves = 0;
    if (!secondKey)
        pressedHalves = isPressed(TOUCH_PRESS_KEYS, key) ? KEY_WHOLE : 0;
    else if (isPressed(TOUCH_HOLD_KEYS, key))
        pressedHalves = KEY_LEFT_HALF;
    else if (isPressed(TOUCH_HOLD_KEYS, secondKey))
        pressedHalves = KEY_RIGHT_HALF;
    x = drawKey(canvas, x, y, name, pressedHalves);
    x = drawSmall(canvas, x + 3, y, text, pressedHalves ? RGB_WHITE : RGB_TEXT) + 5;
    if (secondKey)
    {
        sTouchAreas.Add(left, top, middle, bottom, TOUCH_HOLD_KEYS, key);
        sTouchAreas.Add(middle, top, x - 3, bottom, TOUCH_HOLD_KEYS, secondKey);
    }
    else
        sTouchAreas.Add(left, top, x - 3, bottom, TOUCH_PRESS_KEYS, key);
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
        ui_fillRound(canvas, ICON_X - 4, ICON_Y - 4, 40, 40, 6, ui_color(RGB_WELL));
        ui_drawIcon(canvas, ICON_X, ICON_Y, box->banner.iconTiles, box->banner.iconPalette);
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
        drawSmall(canvas, getCenteredX(CONTENT_X - 2, 11, symbol, gFontSmall), y, symbol, RGB_WHITE);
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
static void drawMode(u32 x, const char* name, bool selected, bool available, bool pressed)
{
    const ui_canvas_t canvas = gBottomCanvas;
    const u32 y = MODE_CARD_Y + OPTION_VALUE_Y;
    const u32 width = (CONTENT_RIGHT - CONTENT_X) / 2;
    if (pressed)
        drawPressed(canvas, x, y - 4, width, 16, 7);
    else if (selected)
        ui_fillRound(canvas, x + 2, y - 2, width - 4, 12, 5, ui_color(RGB_ACCENT));
    drawSmall(canvas, getCenteredX(x, width, name, gFontSmall), y, name,
        selected || pressed ? RGB_WHITE : (available ? RGB_TEXT : RGB_DISABLED));
}

/// @brief Draws the two buttons that change the mode. Each of them can be touched.
static void drawModeKeys()
{
    const ui_canvas_t canvas = gBottomCanvas;
    const char* text = " Change";
    const u32 y = MODE_CARD_Y + OPTION_TITLE_Y;
    const u32 textX = CONTENT_RIGHT - ui_getTextWidth(text, gFontSmall);
    const u32 rightX = textX - getKeyWidth(UI_SYMBOL_RIGHT);
    const u32 leftX = rightX - ARROW_KEY_GAP - getKeyWidth(UI_SYMBOL_LEFT);
    bool leftPressed = isPressed(TOUCH_CHANGE_MODE, CHEAT_MENU_KEY_LEFT);
    bool rightPressed = isPressed(TOUCH_CHANGE_MODE, CHEAT_MENU_KEY_RIGHT);
    const u32 rgb = getSelectionKeyRgb(OPTION_MODE);
    drawKey(canvas, leftX, y, UI_SYMBOL_LEFT, leftPressed ? KEY_WHOLE : 0, rgb);
    drawKey(canvas, rightX, y, UI_SYMBOL_RIGHT, rightPressed ? KEY_WHOLE : 0, rgb);
    drawSmall(canvas, textX, y, text, getCardTextRgb(OPTION_MODE, leftPressed || rightPressed));
    const u32 middle = rightX - ARROW_KEY_GAP / 2;
    const u32 bottom = MODE_CARD_Y + OPTION_VALUE_Y - 5;
    sTouchAreas.Add(leftX - 8, MODE_CARD_Y, middle, bottom, TOUCH_CHANGE_MODE, CHEAT_MENU_KEY_LEFT);
    sTouchAreas.Add(middle, MODE_CARD_Y, textX + 3, bottom, TOUCH_CHANGE_MODE, CHEAT_MENU_KEY_RIGHT);
}

static void drawModeCard(const parasite_mailbox_t* box)
{
    const ui_canvas_t canvas = gBottomCanvas;
    drawCard(canvas, MODE_CARD_Y, OPTION_CARD_HEIGHT, false, sOption == OPTION_MODE);
    drawSmall(canvas, CONTENT_X, MODE_CARD_Y + OPTION_TITLE_Y, "Start the game in", RGB_TEXT);
    ui_fillRound(canvas, CONTENT_X, MODE_CARD_Y + OPTION_VALUE_Y - 4, CONTENT_RIGHT - CONTENT_X, 16, 7,
        ui_color(RGB_WELL));
    // Like the real Pico Loader: DSi mode if the console runs in DSi mode and the game supports it. A game that supports
    // both modes can be set to DS mode.
    bool known = box->step > PARASITE_STEP_SD_CARD;
    bool canSelect = isOptionAvailable(box, OPTION_MODE);
    bool dsiMode = dsMode_isConsoleInDsiMode() && (box->romUnitCode & NDS_HEADER_UNIT_CODE_SUPPORTS_DSI_MODE) &&
        !(canSelect && box->startInDsMode);
    if (canSelect)
    {
        drawModeKeys();
        const u32 valueTop = MODE_CARD_Y + OPTION_VALUE_Y - 5;
        const u32 bottom = MODE_CARD_Y + OPTION_CARD_HEIGHT;
        sTouchAreas.Add(CARD_X, valueTop, SCREEN_WIDTH / 2, bottom, TOUCH_SET_MODE, true);
        sTouchAreas.Add(SCREEN_WIDTH / 2, valueTop, CARD_X + CARD_WIDTH, bottom, TOUCH_SET_MODE, false);
    }
    drawMode(CONTENT_X, "DS mode", known && !dsiMode, canSelect, isPressed(TOUCH_SET_MODE, true));
    drawMode(SCREEN_WIDTH / 2, "DSi mode", known && dsiMode, canSelect, isPressed(TOUCH_SET_MODE, false));
}

static void drawHotkeyCard(const parasite_mailbox_t* box)
{
    const ui_canvas_t canvas = gBottomCanvas;
    bool pressed = isPressed(TOUCH_OPEN_EDITOR);
    drawCard(canvas, HOTKEY_CARD_Y, OPTION_CARD_HEIGHT, pressed, sOption == OPTION_HOTKEY);
    drawSmall(canvas, CONTENT_X, HOTKEY_CARD_Y + OPTION_TITLE_Y, "In-game menu", RGB_TEXT);
    if (box->step == PARASITE_STEP_DONE && !box->installCheatMenu)
    {
        drawSmall(canvas, CONTENT_X, HOTKEY_CARD_Y + OPTION_VALUE_Y, "Not available", RGB_DIM);
        return;
    }
    // The arm7 part loads the saved combination before the cheat menu step; until then box->hotkey is the default.
    if (box->step >= PARASITE_STEP_CHEAT_MENU)
    {
        drawChangeHint(canvas, HOTKEY_CARD_Y, "Start", pressed, getCardTextRgb(OPTION_HOTKEY, pressed));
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
    bool pressed = isPressed(TOUCH_PRESS_KEYS, CHEAT_MENU_KEY_SELECT);
    drawCard(canvas, DNS_CARD_Y, OPTION_CARD_HEIGHT, pressed, sOption == OPTION_DNS);
    drawSmall(canvas, CONTENT_X, DNS_CARD_Y + OPTION_TITLE_Y, "DNS", RGB_TEXT);
    // The game gets the DNS server through the cheat list.
    if (box->step == PARASITE_STEP_DONE && !box->installCheatMenu)
    {
        drawSmall(canvas, CONTENT_X, DNS_CARD_Y + OPTION_VALUE_Y, "Not available", RGB_DIM);
        return;
    }
    // The arm7 part loads the last choice before the cheat menu step.
    if (box->step < PARASITE_STEP_CHEAT_MENU)
        return;
    const u32 textRgb = getCardTextRgb(OPTION_DNS, pressed);
    drawChangeHint(canvas, DNS_CARD_Y, "Select", pressed, textRgb);
    sTouchAreas.Add(CARD_X, DNS_CARD_Y, CARD_X + CARD_WIDTH, DNS_CARD_Y + OPTION_CARD_HEIGHT, TOUCH_PRESS_KEYS,
        CHEAT_MENU_KEY_SELECT);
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
    drawSmallRight(canvas, CONTENT_RIGHT, y, address, textRgb);
}

/// @brief Draws the digits of the custom address so that they end at \p right. The selected digit is yellow.
static void drawDnsDigits(u32 right, u32 y)
{
    const ui_canvas_t canvas = gBottomCanvas;
    const u32 digitWidth = ui_getTextWidth("0", gFontSmall);
    const u32 dotWidth = ui_getTextWidth(".", gFontSmall);
    u32 x = right - DnsEditor::DIGIT_COUNT * digitWidth - (DnsEditor::NUMBER_COUNT - 1) * dotWidth;
    ui_fillRound(canvas, x - 5, y - 4, right - x + 10, 16, 5, ui_color(RGB_WELL));
    for (u32 i = 0; i < DnsEditor::DIGIT_COUNT; i++)
    {
        if (i != 0 && i % DnsEditor::DIGITS_PER_NUMBER == 0)
            x = drawSmall(canvas, x, y, ".", RGB_DIM);
        if (isPressed(TOUCH_DNS_DIGIT, i))
            drawPressed(canvas, x - 2, y - 4, digitWidth + 4, 16, 4);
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
    ui_drawText(canvas, CARD_X + 4, 10, "DNS", gFontLarge, ui_color(RGB_WHITE));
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
        bool pressed = isPressed(TOUCH_DNS_SERVER, i);
        bool selected = pressed || i == sDnsEditor.cursor;
        u32 y = rowY + DNS_LIST_TEXT_Y;
        if (pressed)
            drawPressed(canvas, CARD_X + 3, rowY, CARD_WIDTH - 6, DNS_LIST_ROW_HEIGHT, 5);
        else if (selected)
        {
            ui_fillRound(canvas, CARD_X + 3, rowY, CARD_WIDTH - 6, DNS_LIST_ROW_HEIGHT, 5,
                ui_color(recommended ? RGB_GREEN : RGB_ACCENT));
        }
        if (!editing || i != DNS_SERVER_CUSTOM)
            sTouchAreas.Add(CARD_X, rowY, CARD_X + CARD_WIDTH, rowY + DNS_LIST_ROW_HEIGHT, TOUCH_DNS_SERVER, i);
        rowY += DNS_LIST_ROW_HEIGHT;
        if (i == box->dnsServer)
            drawSmall(canvas, CONTENT_X, y, UI_SYMBOL_CHECK, selected ? RGB_WHITE : RGB_LIGHT_GREEN);
        drawSmall(canvas, DNS_LIST_NAME_X, y, getDnsServerName(i),
            recommended && !selected ? RGB_LIGHT_GREEN : RGB_WHITE);
        if (i == DNS_SERVER_CUSTOM && editing)
        {
            drawDnsDigits(CONTENT_RIGHT - 3, y);
            continue;
        }
        char address[16];
        getDnsAddressText(box, i, address, sizeof(address));
        drawSmallRight(canvas, CONTENT_RIGHT, y, address, selected ? RGB_WHITE : RGB_DIM);
    }

    // Everything stays in place when the text for A changes and when the address is edited.
    static const char sUpDown[] = UI_SYMBOL_UP " " UI_SYMBOL_DOWN;
    bool canEdit = !editing && sDnsEditor.cursor == DNS_SERVER_CUSTOM;
    u32 x = drawKeyHelp(canvas, CARD_X + 2, DNS_HELP_Y, "A", canEdit ? "Edit" : "Select", CHEAT_MENU_KEY_A);
    if (canEdit)
        x += ui_getTextWidth("Select", gFontSmall) - ui_getTextWidth("Edit", gFontSmall);
    x = drawKeyHelp(canvas, x, DNS_HELP_Y, "B", "Back", CHEAT_MENU_KEY_B);
    if (editing)
    {
        x = drawKeyHelp(canvas, x, DNS_HELP_Y, UI_SYMBOL_LEFT " " UI_SYMBOL_RIGHT, "Move", CHEAT_MENU_KEY_LEFT,
            CHEAT_MENU_KEY_RIGHT);
        drawKeyHelp(canvas, x, DNS_HELP_Y, sUpDown, "Change", CHEAT_MENU_KEY_UP, CHEAT_MENU_KEY_DOWN);
    }
    else
        drawKeyHelp(canvas, x, DNS_HELP_Y, sUpDown, "Move", CHEAT_MENU_KEY_UP, CHEAT_MENU_KEY_DOWN);
}

/// @brief Draws a line of the help of the hotkey editor, which can be touched.
static void drawEditorHelp(u32 y, const char* key, const char* text, u32 rgb, TouchAction action)
{
    const ui_canvas_t canvas = gBottomCanvas;
    bool pressed = isPressed(action);
    if (pressed)
        drawPressed(canvas, CARD_X, y - 5, CARD_WIDTH, EDITOR_HELP_HEIGHT, 7);
    u32 x = drawKey(canvas, CONTENT_X, y, key, pressed ? KEY_WHOLE : 0);
    drawSmall(canvas, x + 6, y, text, pressed ? RGB_WHITE : rgb);
    sTouchAreas.Add(0, y - 5, SCREEN_WIDTH, y - 5 + EDITOR_HELP_HEIGHT, action);
}

static void drawHotkeyEditor()
{
    const ui_canvas_t canvas = gBottomCanvas;
    ui_drawText(canvas, CARD_X + 4, 11, "Change Hotkey", gFontLarge, ui_color(RGB_WHITE));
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

    u32 y = EDITOR_HELP_Y;
    if (sEditor.state == HotkeyEditor::SAVED)
        drawEditorHelp(y, "A", "Continue", RGB_WHITE, TOUCH_EDITOR_EXIT);
    else if (canSave)
        drawEditorHelp(y, "Start", "Hold 1 second to save to SD", RGB_WHITE, TOUCH_EDITOR_SAVE);
    y += EDITOR_HELP_HEIGHT;
    // After a save there is nothing left to cancel.
    if (sEditor.state != HotkeyEditor::SAVED)
        drawEditorHelp(y, "X", "Press to exit without saving", RGB_WHITE, TOUCH_EDITOR_EXIT);
    y += EDITOR_HELP_HEIGHT;
    if (sEditor.ResetSeconds())
    {
        char countdown[32];
        mini_snprintf(countdown, sizeof(countdown), "Reset to default in %u...", sEditor.ResetSeconds());
        drawEditorHelp(y, "X", countdown, RGB_YELLOW, TOUCH_EDITOR_RESET);
    }
    else
        drawEditorHelp(y, "X", "Hold 5 seconds to reset to default", RGB_TEXT, TOUCH_EDITOR_RESET);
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
            sTouchAreas.Add(CARD_X, START_BAR_Y, PAUSE_RIGHT, bottom, TOUCH_PAUSE);
            sTouchAreas.Add(PAUSE_RIGHT, START_BAR_Y, CARD_X + CARD_WIDTH, bottom, TOUCH_START);
        }
    }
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
        drawPressed(gBottomCanvas, x, START_BAR_Y, width, START_BAR_HEIGHT, START_BAR_RADIUS);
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
    bool done = step == PARASITE_STEP_DONE && sCountdownTotal != 0;
    bool paused = done && sPaused;
    u32 seconds = (sCountdown + STATUS_SCREEN_FRAMES_PER_SECOND - 1) / STATUS_SCREEN_FRAMES_PER_SECOND;
    u32 width = done ? CARD_WIDTH * sCountdown / sCountdownTotal : CARD_WIDTH * step / PARASITE_STEP_CHEAT_MENU;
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
        drawStartBarOption(CARD_X, CARD_WIDTH, sOption == OPTION_START, false, filledRight, filledRgb);
        drawCentered(canvas, textY, "Preparing the game...", gFontSmall, RGB_WHITE);
        return true;
    }
    const bool pausePressed = isPressed(TOUCH_PAUSE);
    const bool startPressed = isPressed(TOUCH_START);
    drawStartBarOption(CARD_X, PAUSE_RIGHT - CARD_X, sOption == OPTION_PAUSE, pausePressed, filledRight, filledRgb);
    drawStartBarOption(START_LEFT, CARD_X + CARD_WIDTH - START_LEFT, sOption == OPTION_START, startPressed, filledRight,
        filledRgb);
    const u32 white = ui_color(RGB_WHITE);
    char text[16];
    mini_snprintf(text, sizeof(text), "%u", seconds);
    const u32 largeY = START_BAR_Y + (START_BAR_HEIGHT - gFontLarge->capitalHeight) / 2;
    u32 x = drawKey(canvas, CONTENT_X, textY, "X", pausePressed ? KEY_WHOLE : 0);
    ui_drawText(canvas, x + 7, largeY, paused ? "Paused" : "Pause", gFontLarge, white);
    ui_drawText(canvas, getCenteredX(CARD_X, CARD_WIDTH, text, gFontLarge), largeY, text, gFontLarge, white);
    x = CONTENT_RIGHT - getKeyWidth("A");
    drawKey(canvas, x, textY, "A", startPressed ? KEY_WHOLE : 0, getSelectionKeyRgb(OPTION_START));
    ui_drawText(canvas, x - 7 - ui_getTextWidth("Start", gFontLarge), largeY, "Start", gFontLarge, white);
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

/// @brief Shows the animated icon of the game, if it has one, on top of the top screen. Must be called in every frame.
/// @param redraw Whether the top screen was drawn again, with the icon that does not move.
static void updateIcon(const parasite_mailbox_t* box, bool redraw)
{
    if (!box->bannerLoaded || !box->iconAnimated)
        return;
    const auto& animation = box->iconAnimation;
    if (sIconFrames == PARASITE_ICON_FRAMES(animation.sequence[sIconIndex]))
    {
        sIconFrames = 0;
        sIconIndex++;
        if (sIconIndex == sizeof(animation.sequence) / sizeof(animation.sequence[0]) ||
            PARASITE_ICON_FRAMES(animation.sequence[sIconIndex]) == 0)
            sIconIndex = 0;
    }
    sIconFrames++;
    u32 entry = animation.sequence[sIconIndex];
    if (entry == sIconEntry && !redraw)
        return;
    sIconEntry = entry;
    ui_presentIcon(ICON_X, ICON_Y, animation.tiles[PARASITE_ICON_TILES(entry)],
        animation.palettes[PARASITE_ICON_PALETTE(entry)], entry & PARASITE_ICON_MIRROR_X,
        entry & PARASITE_ICON_MIRROR_Y, RGB_WELL);
}

/// @brief Draws what changed since the last call and copies it to the screens.
static void draw(const parasite_mailbox_t* box)
{
    TopState top = { box->step, box->error, box->bannerLoaded };
    BottomState bottom = { box->step, isFatal(box), box->hotkey, box->startInDsMode, sEditor.state, sEditor.candidate,
        sEditor.ResetSeconds(), box->dnsServer, box->dnsCustomAddress, sDnsEditor.state,
        sDnsEditor.cursor, { }, sDnsEditor.position, sDnsEditor.invalid,
        sOption, sPressed.action, sPressed.value };
    memcpy(bottom.dnsNumbers, sDnsEditor.numbers, sizeof(bottom.dnsNumbers));
    bool drawTop = !sScreensOn || memcmp(&top, &sTopState, sizeof(top)) != 0;
    bool drawBottom = !sScreensOn || memcmp(&bottom, &sBottomState, sizeof(bottom)) != 0;
    if (!drawTop)
        updateIcon(box, false);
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
        updateIcon(box, true);
        return;
    }
    if (drawTop)
    {
        ui_present(gTopCanvas);
        updateIcon(box, true);
    }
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

bool statusScreen_restartsCountdown()
{
    return sRestartsCountdown;
}

bool statusScreen_isPaused()
{
    return sPaused || sPenActive || sPressed.action != TOUCH_NONE;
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
            sEditor.requested = true;
            break;
        case TOUCH_START:
            sStartRequested = true;
            break;
        case TOUCH_PAUSE:
            sPaused = !sPaused;
            break;
        case TOUCH_DNS_SERVER:
            sDnsEditor.MoveTo(area.value);
            sTouchKeys = CHEAT_MENU_KEY_A;
            break;
        case TOUCH_DNS_DIGIT:
            if (sDnsEditor.position != area.value)
                sDnsEditor.position = area.value;
            else if (sTouch.pressed)
                sTouchKeys = CHEAT_MENU_KEY_UP;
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

/// @brief Follows the pen: what is below it looks pressed. Most of it acts when the pen is lifted, so the pen can still
///        move to something else, or away from everything.
static void updateTouch(parasite_mailbox_t* box)
{
    touch_updateInput(&sTouch, box->touchState);
    if (!sTouch.down || sTouch.pressed)
        sTouchKeys = 0;
    // What the pen touches is what was drawn in the previous frame.
    const TouchArea* area = sTouchAreas.Find(sTouch.x, sTouch.y);
    const TouchAction action = area ? area->action : TOUCH_NONE;
    const bool actsAtOnce = action != TOUCH_NONE && action < TOUCH_PRESS_KEYS;
    if (sTouch.pressed)
    {
        sPenActive = true;
        sPenHolds = actsAtOnce;
        sPressed.action = TOUCH_NONE;
    }
    if (sTouch.down && sPenActive && (actsAtOnce || !sPenHolds) &&
        (action != sPressed.action || (area && area->value != sPressed.value)))
    {
        sPressed = { action, area ? area->value : 0, 0 };
        sTouchKeys = 0;
        if (actsAtOnce)
            handleTouch(box, *area);
    }
    if (!sTouch.down)
        sPenActive = false;
    if (sPressed.action == TOUCH_NONE)
        return;
    sPressed.frames++;
    if (sTouch.down || sPressed.frames <= PRESSED_FRAMES)
        return;
    if (action == sPressed.action && !actsAtOnce)
        handleTouch(box, *area);
    sPressed.action = TOUCH_NONE;
}

/// @brief Does what the selected option does. Returns false if that is not possible yet.
static bool useOption(parasite_mailbox_t* box)
{
    if (sOption == OPTION_MODE)
        box->startInDsMode = !box->startInDsMode;
    else if (sOption == OPTION_HOTKEY)
        sEditor.requested = true;
    else if (box->step != PARASITE_STEP_DONE)
        return false;
    else if (sOption == OPTION_DNS)
        sDnsEditor.Open(box);
    else if (sOption == OPTION_PAUSE)
        sPaused = !sPaused;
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
        sPaused = !sPaused;
    sHeldX = heldX;

    u32 keys = ~REG_KEYINPUT & CHEAT_MENU_KEY_MASK;
    // Only one of the editors can be open. In the hotkey editor, the buttons are what is edited, so the pen does not
    // hold any.
    if (sDnsEditor.state == DnsEditor::IDLE)
        sEditor.Update(keys, box);
    keys |= sTouchKeys;
    if (sEditor.state == HotkeyEditor::IDLE)
        sDnsEditor.Update(keys, box->step == PARASITE_STEP_DONE && box->installCheatMenu, box);
    const u32 directions = sKeyRepeat.Update(keys, keys & ~sPreviousKeys);
    sPreviousKeys = keys;
    if (statusScreen_editorActive() || isFatal(box))
    {
        sSelectReleased = false;
        return;
    }
    // Up and Down move to the next option that is available, also from the last one to the first one.
    u32 move = directions & CHEAT_MENU_KEY_UP ? OPTION_ROW_COUNT - 1 : (directions & CHEAT_MENU_KEY_DOWN ? 1 : 0);
    if (move)
    {
        if (sOption == OPTION_PAUSE)
            sOption = OPTION_START;
        do
            sOption = (sOption + move) % OPTION_ROW_COUNT;
        while (!isOptionAvailable(box, sOption));
    }
    else if (!isOptionAvailable(box, sOption))
    {
        sOption = OPTION_START;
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
    if (sOption == OPTION_MODE)
        box->startInDsMode = !box->startInDsMode;
    else if (sOption == OPTION_DNS)
        box->dnsServer = DnsEditor::GetNeighbor(box->dnsServer, directions & CHEAT_MENU_KEY_RIGHT);
    else if (sOption == OPTION_PAUSE)
        sOption = OPTION_START;
    else if (sOption == OPTION_START && box->step == PARASITE_STEP_DONE)
        sOption = OPTION_PAUSE;
}

void statusScreen_update(parasite_mailbox_t* box)
{
    while (REG_VCOUNT == 192);
    while (REG_VCOUNT != 192);
    if (!sShown)
        return;
    const u32 option = sOption;
    const u32 startInDsMode = box->startInDsMode;
    const u32 dnsServer = box->dnsServer;
    const u32 editorState = sEditor.state;
    const u32 dnsEditorState = sDnsEditor.state;
    handleInput(box);
    // On another screen, the pen must be lifted before it can press something.
    if (sEditor.state != editorState || sDnsEditor.state != dnsEditorState)
    {
        sPenActive = false;
        sPressed.action = TOUCH_NONE;
        sTouchKeys = 0;
    }
    sRestartsCountdown = sOption != option || box->startInDsMode != startInDsMode || box->dnsServer != dnsServer;
    draw(box);
}
