// The settings file of the parasite: lines of the form "name: value". The case of letters, spaces around the names and
// values, empty lines and everything after a # do not matter.

#include "common.h"
#include <string.h>
#include "ParasiteDefinitions.h"
#include "ParasiteSettings.h"

#define MAX_FILE_SIZE   1024

static const char sDefaultFile[] =
    "#on / off\r\n"
    "parasite: on\r\n"
    "#auto / DS force\r\n"
    "menu: auto\r\n"
    "#game / menu\r\n"
    "soft reset: game\r\n";

static const parasite_settings_t sDefaultSettings = { true, false, false };

static char toLower(char c)
{
    return c >= 'A' && c <= 'Z' ? c + ('a' - 'A') : c;
}

static bool isSpace(char c)
{
    return c == ' ' || c == '\t';
}

/// @brief Returns whether the text from \p start to \p end is \p expected (in lower case), without the spaces around
///        it.
static bool isText(const char* start, const char* end, const char* expected)
{
    while (start != end && isSpace(*start))
        start++;
    while (start != end && isSpace(end[-1]))
        end--;
    for (; start != end; start++, expected++)
    {
        if (*expected == 0 || toLower(*start) != *expected)
            return false;
    }
    return *expected == 0;
}

/// @brief Reads one of the two values of a setting. Returns false if the value is neither of them.
static bool parseValue(const char* start, const char* end, const char* falseText, const char* trueText, bool& value)
{
    value = isText(start, end, trueText);
    return value || isText(start, end, falseText);
}

/// @brief Reads the settings from the content of the file. Returns false unless each setting is there exactly once with
///        a valid value, and nothing else.
static bool parse(const char* text, const char* textEnd, parasite_settings_t& settings)
{
    // Some editors put a byte order mark before the text.
    if (textEnd - text >= 3 && memcmp(text, "\xEF\xBB\xBF", 3) == 0)
        text += 3;
    bool hasParasite = false;
    bool hasMenu = false;
    bool hasSoftReset = false;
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
        if (isText(line, lineEnd, ""))
            continue;
        auto colon = (const char*)memchr(line, ':', lineEnd - line);
        if (!colon)
            return false;
        bool* found;
        bool valid;
        if (isText(line, colon, "parasite"))
        {
            found = &hasParasite;
            valid = parseValue(colon + 1, lineEnd, "off", "on", settings.parasiteOn);
        }
        else if (isText(line, colon, "menu"))
        {
            found = &hasMenu;
            valid = parseValue(colon + 1, lineEnd, "auto", "ds force", settings.forceDsMode);
        }
        else if (isText(line, colon, "soft reset"))
        {
            found = &hasSoftReset;
            valid = parseValue(colon + 1, lineEnd, "game", "menu", settings.menuAfterSoftReset);
        }
        else
            return false;
        if (!valid || *found)
            return false;
        *found = true;
    }
    return hasParasite && hasMenu && hasSoftReset;
}

parasite_settings_t parasiteSettings_load()
{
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
        parasite_settings_t settings;
        if (result == FR_OK && fits && parse(text, text + size, settings))
            return settings;
    }
    // After a read error, the file stays as it is.
    if ((result == FR_OK || result == FR_NO_FILE) &&
        f_open(&file, PARASITE_SETTINGS_PATH, FA_CREATE_ALWAYS | FA_WRITE) == FR_OK)
    {
        UINT written;
        f_write(&file, sDefaultFile, sizeof(sDefaultFile) - 1, &written);
        f_close(&file);
    }
    return sDefaultSettings;
}
