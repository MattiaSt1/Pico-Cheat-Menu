// The settings files of the parasite: one for all games, and one for each game with settings of its own. They have
// lines of the form "name: value". The case of letters, spaces around the names and values, empty lines and everything
// after a # do not matter.

#include "common.h"
#include <initializer_list>
#include <string.h>
#include "ParasiteDefinitions.h"
#include "FileHelpers.h"
#include "ParasiteSettings.h"
#include "dnsAddress.h"

#define MAX_FILE_SIZE   1024
#define MAX_VALUES      GAME_LANGUAGE_COUNT

/// @brief The text of a setting of a game that uses the value for all games.
#define AUTO_TEXT       "auto"

/// @brief How a setting is written in the file.
typedef struct
{
    const char* name;

    /// @brief The comment above the setting, or \c nullptr if it has none.
    const char* choices;

    /// @brief The text of each value, or \c nullptr after the last one. A setting without any texts is an address.
    const char* values[MAX_VALUES];
} setting_text_t;

static_assert(DNS_SERVER_COUNT <= MAX_VALUES);

static const setting_text_t sSettings[SETTING_COUNT] =
{
    { "parasite", "on / off", { "on", "off" } },
    { "soft reset", "game / menu", { "game", "menu" } },
    { "language", "console / japanese / english / french / german / italian / spanish",
        { "console", "japanese", "english", "french", "german", "italian", "spanish" } },
    { "cpu", "console / 134 MHz / 67 MHz", { "console", "134 MHz", "67 MHz" } },
    { "wifi", "console / dsi / ds", { "console", "dsi", "ds" } },
    { "dns", "kaeru / wiimmfi / altwfc / wiilink / custom / console",
        { "kaeru", "wiimmfi", "altwfc", "wiilink", "custom", "console" } },
    { "custom dns", nullptr, { } },
    { "menu", "auto / DS force", { "auto", "DS force" } }
};

static bool isAddress(const setting_text_t& setting)
{
    return !setting.values[0];
}

/// @brief Returns how many settings are in a file: a game only has those with a row on the settings screen.
static u32 getSettingCount(bool forGame)
{
    return forGame ? SETTING_ROW_COUNT : SETTING_COUNT;
}

// ---- Reading ----

static char toLower(char c)
{
    return c >= 'A' && c <= 'Z' ? c + ('a' - 'A') : c;
}

static bool isSpace(char c)
{
    return c == ' ' || c == '\t';
}

/// @brief Excludes the spaces at both ends of a text.
static void trimSpaces(const char*& start, const char*& end)
{
    while (start != end && isSpace(*start))
        start++;
    while (start != end && isSpace(end[-1]))
        end--;
}

/// @brief Returns whether the text from \p start to \p end is \p expected, without the spaces around it.
static bool isText(const char* start, const char* end, const char* expected)
{
    trimSpaces(start, end);
    for (; start != end; start++, expected++)
    {
        if (*expected == 0 || toLower(*start) != toLower(*expected))
            return false;
    }
    return *expected == 0;
}

/// @brief Reads four numbers with dots between them. Returns false, without changing \p address, if the text is
///        something else or if a DNS server cannot have the address.
static bool parseAddress(const char* start, const char* end, u32& address)
{
    trimSpaces(start, end);
    u32 result = 0;
    for (u32 i = 0; i < 4; i++)
    {
        if (i != 0 && (start == end || *start++ != '.'))
            return false;
        const char* digits = start;
        u32 number = 0;
        for (; start != end && *start >= '0' && *start <= '9'; start++)
        {
            number = number * 10 + (*start - '0');
            if (number > 255)
                return false;
        }
        if (start == digits)
            return false;
        result |= number << (8 * i);
    }
    if (start != end || !dnsServer_isValidAddress(result))
        return false;
    address = result;
    return true;
}

/// @brief Reads the value of a setting. Returns false, without changing \p value, if it is not valid.
/// @param forGame Whether it is the value of a game.
static bool parseValue(const setting_text_t& setting, const char* start, const char* end, bool forGame, u32& value)
{
    if (forGame && isText(start, end, AUTO_TEXT))
    {
        value = SETTING_GAME_AUTO;
        return true;
    }
    if (isAddress(setting))
        return parseAddress(start, end, value);
    for (u32 i = 0; i < MAX_VALUES && setting.values[i]; i++)
    {
        if (isText(start, end, setting.values[i]))
        {
            value = forGame ? i + 1 : i;
            return true;
        }
    }
    return false;
}

/// @brief Reads the line of a setting. Returns false, without changing any setting, if there is no such setting, if it
///        was already there or if the value is not valid.
/// @param found The settings that were already there, with a bit for each.
static bool parseLine(const char* line, const char* lineEnd, bool forGame, u32* slots, u32& found)
{
    auto colon = (const char*)memchr(line, ':', lineEnd - line);
    if (!colon)
        return false;
    for (u32 i = 0; i < getSettingCount(forGame); i++)
    {
        if (!isText(line, colon, sSettings[i].name))
            continue;
        if ((found & (1 << i)) ||
            !parseValue(sSettings[i], colon + 1, lineEnd, forGame, slots[setting_getSlot(i, forGame)]))
            return false;
        found |= 1 << i;
        return true;
    }
    return false;
}

/// @brief Reads the settings from the content of the file. A setting without a valid line does not change. Returns
///        whether each setting is there exactly once with a valid value, and nothing else.
static bool parse(const char* text, const char* textEnd, bool forGame, u32* slots)
{
    // Some editors put a byte order mark before the text.
    if (textEnd - text >= 3 && memcmp(text, "\xEF\xBB\xBF", 3) == 0)
        text += 3;
    bool valid = true;
    u32 found = 0;
    while (text != textEnd)
    {
        const char* line = text;
        while (text != textEnd && *text != '\r' && *text != '\n')
            text++;
        const char* lineEnd = text;
        if (text != textEnd)
            text++;
        if (auto comment = (const char*)memchr(line, '#', lineEnd - line))
            lineEnd = comment;
        if (!isText(line, lineEnd, "") && !parseLine(line, lineEnd, forGame, slots, found))
            valid = false;
    }
    return valid && found == (1u << getSettingCount(forGame)) - 1;
}

// ---- Writing ----

static void append(char* text, std::initializer_list<const char*> parts)
{
    for (auto part : parts)
        strcat(text, part);
}

/// @brief Writes a settings file, with an empty line between the groups of settings. Returns false on an error.
/// @param title A comment for the first line, or \c nullptr if there is none.
static bool writeFile(const char* path, bool forGame, const char* title, const u32* slots)
{
    char text[MAX_FILE_SIZE];
    text[0] = 0;
    if (title)
        append(text, { "# ", title, "\r\n\r\n" });
    for (u32 i = 0; i < getSettingCount(forGame); i++)
    {
        const auto& setting = sSettings[i];
        const u32 slot = slots[setting_getSlot(i, forGame)];
        char address[DNS_ADDRESS_TEXT_SIZE];
        const char* value;
        if (forGame)
            value = slot == SETTING_GAME_AUTO ? AUTO_TEXT : setting.values[slot - 1];
        else
            value = isAddress(setting) ? dnsAddress_toText(slot, address) : setting.values[slot];
        if (setting_startsNewGroup(i))
            append(text, { "\r\n" });
        if (setting.choices)
            append(text, { "#", forGame ? AUTO_TEXT " / " : "", setting.choices, "\r\n" });
        append(text, { setting.name, ": ", value, "\r\n" });
    }
    return file_replace(path, text, strlen(text));
}

/// @brief Reads a settings file. The settings that it does not have, or not with a valid value, do not change.
/// @param valid Set to whether the file has all settings and nothing else.
static FRESULT readFile(const char* path, bool forGame, u32* slots, bool& valid)
{
    valid = false;
    FIL file;
    FRESULT result = f_open(&file, path, FA_READ);
    if (result != FR_OK)
        return result;
    char text[MAX_FILE_SIZE];
    UINT size = 0;
    const bool fits = f_size(&file) <= sizeof(text);
    if (fits)
        result = f_read(&file, text, sizeof(text), &size);
    f_close(&file);
    if (result == FR_OK && fits)
        valid = parse(text, text + size, forGame, slots);
    return result;
}

// ---- The file of the game ----

#define GAME_PATH_SIZE  (sizeof(PARASITE_GAME_SETTINGS_PATH) + sizeof("/CODE-0000.txt"))

/// @brief Builds the path of the settings file of the game from its code and the checksum of its header. Returns false
///        if the header of the game cannot be read.
static bool getGamePath(const parasite_mailbox_t* box, char path[GAME_PATH_SIZE])
{
    if (!parasite_hasGame(box))
        return false;
    strcpy(path, PARASITE_GAME_SETTINGS_PATH "/");
    char* end = path + strlen(path);
    for (u32 i = 0; i < 4; i++)
    {
        const char c = box->game.gameCode >> (8 * i);
        *end++ = (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') ? c : '_';
    }
    *end++ = '-';
    for (int shift = 12; shift >= 0; shift -= 4)
        *end++ = "0123456789ABCDEF"[(box->game.headerCrc >> shift) & 0xF];
    strcpy(end, ".txt");
    return true;
}

/// @brief Writes the settings file of the game, or deletes it if the game has no settings of its own.
static bool saveGame(const parasite_mailbox_t* box, const u32* slots)
{
    char path[GAME_PATH_SIZE];
    if (!getGamePath(box, path))
        return false;
    bool isAuto = true;
    for (u32 i = 0; i < SETTING_ROW_COUNT; i++)
        isAuto &= slots[setting_getSlot(i, true)] == SETTING_GAME_AUTO;
    if (isAuto)
    {
        const FRESULT result = f_unlink(path);
        return result == FR_OK || result == FR_NO_FILE || result == FR_NO_PATH;
    }
    f_mkdir(PARASITE_GAME_SETTINGS_PATH); // fails if the folder exists already
    const char* slash = strrchr(box->romPath, '/');
    return writeFile(path, true, slash ? slash + 1 : box->romPath, slots);
}

// ---- The settings of the parasite ----

/// @brief Stores the settings in the mailbox, with the values that apply to the game.
static void store(parasite_mailbox_t* box, const u32* slots)
{
    for (u32 i = 0; i < SETTING_SLOT_COUNT; i++)
        box->settingSlots[i] = slots[i];
    for (u32 i = 0; i < SETTING_COUNT; i++)
        box->settings[i] = setting_getValue(slots, i);
}

void parasiteSettings_load(parasite_mailbox_t* box)
{
    u32 slots[SETTING_SLOT_COUNT] = { };
    bool valid;
    const FRESULT result = readFile(PARASITE_SETTINGS_PATH, false, slots, valid);
    // A file that lacks settings is written again with their default values. After a read error, it is not changed.
    if (!valid && (result == FR_OK || result == FR_NO_FILE))
        writeFile(PARASITE_SETTINGS_PATH, false, nullptr, slots);
    char gamePath[GAME_PATH_SIZE];
    if (getGamePath(box, gamePath))
        readFile(gamePath, true, slots, valid);
    store(box, slots);
}

void parasiteSettings_apply(parasite_mailbox_t* box)
{
    u32 slots[SETTING_SLOT_COUNT];
    for (u32 i = 0; i < SETTING_SLOT_COUNT; i++)
        slots[i] = box->requestedSlots[i];
    store(box, slots);
}

bool parasiteSettings_save(const parasite_mailbox_t* box)
{
    u32 slots[SETTING_SLOT_COUNT];
    for (u32 i = 0; i < SETTING_SLOT_COUNT; i++)
        slots[i] = box->settingSlots[i];
    bool saved = writeFile(PARASITE_SETTINGS_PATH, false, nullptr, slots);
    if (parasite_hasGame(box))
        saved = saveGame(box, slots) && saved;
    return saved;
}
