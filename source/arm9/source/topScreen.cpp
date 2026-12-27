#include <nds/ndstypes.h>
#include <string.h>
#include "core/mini-printf.h"
#include "../../include/picoLoader7.h"
#include "widgets.h"
#include "statusState.h"
#include "topScreen.h"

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

/// @brief Longest text that is copied from the rom or from its path, with the 0 at the end.
#define TEXT_BUFFER_SIZE        128

/// @brief The animation of the icon: the entry that is shown, the frames that it was shown for and the entry that was
///        last drawn.
static u32 sIconIndex;
static u32 sIconFrames;
static u32 sIconEntry;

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

/// @brief Draws the card with the icon and the title of the game, or its file name if the rom has no title. Returns
///        whether the title is shown.
static bool drawGameCard(const parasite_mailbox_t* box)
{
    const ui_canvas_t canvas = gTopCanvas;
    ui_drawCard(canvas, GAME_CARD_Y, GAME_CARD_HEIGHT);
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
        lineCount = ui_wrapText(text, CONTENT_RIGHT - x, lines, 3);
    u32 height = (lineCount - 1) * lineHeight + (large ? gFontLarge->capitalHeight : gFontSmall->capitalHeight);
    u32 y = GAME_CARD_Y + (GAME_CARD_HEIGHT - height) / 2;
    ui_drawText(canvas, x, y, lines[0], large ? gFontLarge : gFontSmall, ui_color(RGB_WHITE), CONTENT_RIGHT);
    y += large ? gFontLarge->capitalHeight - gFontSmall->capitalHeight : 0;
    for (u32 i = 1; i < lineCount; i++)
    {
        y += lineHeight;
        ui_drawSmall(canvas, x, y, lines[i], hasPublisher && i == lineCount - 1 ? RGB_DIM : RGB_WHITE,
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
        ui_drawSmall(canvas, ui_getCenteredX(CONTENT_X - 2, 11, symbol, gFontSmall), y, symbol, RGB_WHITE);
        ui_drawSmallRight(canvas, CONTENT_RIGHT, y, result, resultRgb);
    }
    else
    {
        ui_fillRound(canvas, CONTENT_X - 2, y - 1, 11, 11, 5, ui_color(waiting ? RGB_DISABLED : RGB_CYAN));
        ui_fillRound(canvas, CONTENT_X, y + 1, 7, 7, 3, ui_color(RGB_CARD));
        if (!waiting)
            ui_drawSmallRight(canvas, CONTENT_RIGHT, y, "...", RGB_CYAN);
    }
    ui_drawSmall(canvas, CONTENT_X + 16, y, label, waiting ? RGB_DISABLED : RGB_WHITE);
}

static const char* getErrorText(u32 error)
{
    switch (error)
    {
        case PARASITE_ERROR_NO_DLDI:            return "No DLDI driver from the launcher";
        case PARASITE_ERROR_SD_CARD:            return "Can't read the SD card";
        case PARASITE_ERROR_REAL_LOADER:        return "Pico Loader not found in /_pico/loader/";
        case PARASITE_ERROR_TURNED_OFF:         return "Turned off in " PARASITE_SETTINGS_PATH;
        case PARASITE_ERROR_GAME_UNSUPPORTED:   return "Game not supported by the menu";
        case PARASITE_ERROR_NO_SEARCH_FILE:     return "Can't create " CHEAT_SEARCH_FILE_PATH;
        case PARASITE_ERROR_NO_GAME_MEMORY:     return "Not enough memory in this game for cheats: all cheats off";
        case PARASITE_ERROR_OUT_OF_MEMORY:      return "Too many cheats for the menu";
        case PARASITE_ERROR_MENU_FILE:          return "Can't write " CHEAT_MENU_FILE_PATH;
        case PARASITE_ERROR_NO_MENU_MEMORY:     return "Not enough memory in this game for the menu";
        case PARASITE_ERROR_LOADER_UNSUPPORTED: return "This Pico Loader version is not supported by the menu";
        default:                                return "";
    }
}

/// @brief Returns the warning for \p databaseStatus (\see CHEAT_DATABASE_OK), or \c nullptr if there is none.
static const char* getDatabaseWarning(u32 databaseStatus)
{
    switch (databaseStatus)
    {
        case CHEAT_DATABASE_DAMAGED:    return "Some cheats in usrcheat.dat are damaged";
        case CHEAT_DATABASE_UNREADABLE: return "Can't read the cheats in usrcheat.dat";
        case CHEAT_DATABASE_FRAGMENTED: return "usrcheat.dat is too fragmented: copy it to the SD card again";
        default:                        return nullptr;
    }
}

/// @brief Draws one or two lines, centered at the bottom of the top screen.
static void drawMessage(const char* const* lines, u32 lineCount, u32 rgb)
{
    u32 y = lineCount == 1 ? MESSAGE_Y + MESSAGE_LINE_HEIGHT / 2 - 1 : MESSAGE_Y;
    for (u32 i = 0; i < lineCount; i++, y += MESSAGE_LINE_HEIGHT)
        ui_drawCentered(gTopCanvas, y, lines[i], gFontSmall, rgb);
}

void topScreen_draw(const parasite_mailbox_t* box)
{
    const ui_canvas_t canvas = gTopCanvas;
    u32 step = box->step;
    u32 error = box->error;
    ui_fillGradient(canvas, 0, 0, SCREEN_WIDTH, HEADER_HEIGHT - 1, RGB_HEADER_TOP, RGB_HEADER_BOTTOM);
    ui_fillRect(canvas, 0, HEADER_HEIGHT - 1, SCREEN_WIDTH, 1, ui_color(RGB_CYAN));
    ui_fillGradient(canvas, 0, HEADER_HEIGHT, SCREEN_WIDTH, SCREEN_HEIGHT - HEADER_HEIGHT, RGB_BACKGROUND_LIGHT,
        RGB_BACKGROUND_DARK);
    ui_drawText(canvas, 10, 8, "Pico Cheat Menu", gFontLarge, ui_color(RGB_WHITE));
    ui_drawSmallRight(canvas, SCREEN_WIDTH - 10, 10, "By Esentasse", RGB_SIGNATURE);
    bool hasTitle = drawGameCard(box);

    // An error before the cheat menu step stops the parasite. The reason why the cheat menu is off is only shown once
    // the arm9 part has decided, since it may still change.
    bool fatal = statusState_isFatal(box);
    ui_drawCard(canvas, STEPS_CARD_Y, STEPS_CARD_HEIGHT);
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
    const char* warning = step == PARASITE_STEP_DONE ? getDatabaseWarning(box->databaseStatus) : nullptr;
    if (fatal || (error != PARASITE_ERROR_NONE && step == PARASITE_STEP_DONE))
    {
        strcpy(text, getErrorText(error));
        drawMessage(lines, ui_wrapText(text, MESSAGE_WIDTH, lines, 2), fatal ? RGB_LIGHT_RED : RGB_YELLOW);
    }
    else if (warning)
    {
        strcpy(text, warning);
        drawMessage(lines, ui_wrapText(text, MESSAGE_WIDTH, lines, 2), RGB_YELLOW);
    }
    else if (hasTitle)
    {
        // The file name tells apart different versions of a game.
        getFileName(((const pload_header7_t*)box->launcherHeader)->loadParams.romPath, text);
        drawMessage(lines, ui_wrapText(text, MESSAGE_WIDTH, lines, 2), RGB_DIM);
    }
}

void topScreen_updateIcon(const parasite_mailbox_t* box, bool redraw)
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
