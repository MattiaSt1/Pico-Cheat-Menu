// The settings file of the parasite: lines of the form "name: value". The case of letters, spaces around the names and
// values, empty lines and everything after a # do not matter.

#include "common.h"
#include <initializer_list>
#include <string.h>
#include "ParasiteDefinitions.h"
#include "FileHelpers.h"
#include "GameList.h"
#include "ParasiteSettings.h"
#include "dnsAddress.h"

#define MAX_FILE_SIZE   1024
#define MAX_VALUES      DNS_SERVER_COUNT

/// @brief How a setting is written in the file.
typedef struct
{
    const char* name;

    /// @brief The comment above the setting, or \c nullptr if it has none.
    const char* choices;

    /// @brief The text of each value, or \c nullptr after the last one. A value that is an exception for the game has
    ///        the text of the value for the other games, which comes before it. A setting without any texts is an
    ///        address.
    const char* values[MAX_VALUES];
} setting_text_t;

static const setting_text_t sSettings[SETTING_COUNT] =
{
    { "parasite", "on / off", { "on", "off" } },
    { "cpu boost", "on / off", { "on", "on", "off" } },
    { "menu", "auto / DS force", { "auto", "DS force" } },
    { "soft reset", "game / menu", { "game", "menu" } },
    { "dns", "kaeru / wiimmfi / altwfc / wiilink / custom / console",
        { "kaeru", "wiimmfi", "altwfc", "wiilink", "custom", "console" } },
    { "custom dns", nullptr, { } }
};

static bool isAddress(const setting_text_t& setting)
{
    return !setting.values[0];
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

/// @brief Moves the ends of a text past the spaces around it.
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
static bool parseValue(const setting_text_t& setting, const char* start, const char* end, u32& value)
{
    if (isAddress(setting))
        return parseAddress(start, end, value);
    for (u32 i = 0; i < MAX_VALUES && setting.values[i]; i++)
    {
        if (isText(start, end, setting.values[i]))
        {
            value = i;
            return true;
        }
    }
    return false;
}

/// @brief Reads the line of a setting. Returns false, without changing any setting, if there is no such setting, if it
///        was already there or if the value is not valid.
/// @param found The settings that were already there, with a bit for each.
static bool parseLine(const char* line, const char* lineEnd, u32* settings, u32& found)
{
    auto colon = (const char*)memchr(line, ':', lineEnd - line);
    if (!colon)
        return false;
    for (u32 i = 0; i < SETTING_COUNT; i++)
    {
        if (!isText(line, colon, sSettings[i].name))
            continue;
        if ((found & (1 << i)) || !parseValue(sSettings[i], colon + 1, lineEnd, settings[i]))
            return false;
        found |= 1 << i;
        return true;
    }
    return false;
}

/// @brief Reads the settings from the content of the file. A setting without a valid line does not change. Returns
///        whether each setting is there exactly once with a valid value, and nothing else.
static bool parse(const char* text, const char* textEnd, u32* settings)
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
        if (!isText(line, lineEnd, "") && !parseLine(line, lineEnd, settings, found))
            valid = false;
    }
    return valid && found == (1 << SETTING_COUNT) - 1;
}

// ---- Writing ----

static void append(char* text, std::initializer_list<const char*> parts)
{
    for (auto part : parts)
        strcat(text, part);
}

/// @brief Writes the settings file. Returns false on an error.
static bool writeFile(const volatile u32* settings)
{
    char text[MAX_FILE_SIZE];
    text[0] = 0;
    for (u32 i = 0; i < SETTING_COUNT; i++)
    {
        const auto& setting = sSettings[i];
        char address[DNS_ADDRESS_TEXT_SIZE];
        const char* value = isAddress(setting) ? dnsAddress_toText(settings[i], address) : setting.values[settings[i]];
        if (setting.choices)
            append(text, { "#", setting.choices, "\r\n" });
        append(text, { setting.name, ": ", value, "\r\n" });
    }
    return file_replace(PARASITE_SETTINGS_PATH, text, strlen(text));
}

/// @brief Reads the settings file. The settings that it does not have, or not with a valid value, are the default ones.
///        In this case, the file is written again with all settings.
static void readFile(u32* settings)
{
    memset(settings, 0, SETTING_COUNT * sizeof(settings[0]));
    FIL file;
    FRESULT result = f_open(&file, PARASITE_SETTINGS_PATH, FA_READ);
    if (result == FR_OK)
    {
        char text[MAX_FILE_SIZE];
        UINT size = 0;
        bool fits = f_size(&file) <= sizeof(text);
        if (fits)
            result = f_read(&file, text, sizeof(text), &size);
        f_close(&file);
        if (result == FR_OK && fits && parse(text, text + size, settings))
            return;
    }
    // After a read error, the file stays as it is.
    if (result == FR_OK || result == FR_NO_FILE)
        writeFile(settings);
}

void parasiteSettings_load(parasite_mailbox_t* box)
{
    u32 settings[SETTING_COUNT];
    readFile(settings);
    if (settings[SETTING_CPU_BOOST] == CPU_BOOST_ON && gameList_contains(PARASITE_NO_CPU_BOOST_PATH, box->game))
        settings[SETTING_CPU_BOOST] = CPU_BOOST_OFF_FOR_GAME;
    for (u32 i = 0; i < SETTING_COUNT; i++)
        box->settings[i] = settings[i];
}

bool parasiteSettings_save(const parasite_mailbox_t* box)
{
    bool saved = writeFile(box->settings);
    // While the boost is off for all games, the games that are an exception stay as they are.
    const u32 cpuBoost = box->settings[SETTING_CPU_BOOST];
    const bool exception = cpuBoost == CPU_BOOST_OFF_FOR_GAME;
    if (cpuBoost != CPU_BOOST_OFF && gameList_contains(PARASITE_NO_CPU_BOOST_PATH, box->game) != exception)
        saved = gameList_set(PARASITE_NO_CPU_BOOST_PATH, box->game, exception) && saved;
    return saved;
}
