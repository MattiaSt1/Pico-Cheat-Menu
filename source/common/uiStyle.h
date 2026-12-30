#pragma once

// The style that the status screen and the in-game cheat menu share: the colors and the round corners.

// The colors (0xRRGGBB).
#define RGB_BACKGROUND_DARK     0x0A0E20
#define RGB_BACKGROUND_LIGHT    0x182044
#define RGB_HEADER_TOP          0x3A5CB0
#define RGB_HEADER_BOTTOM       0x20366E
#define RGB_CARD                0x223060
#define RGB_CARD_BORDER         0x385090
#define RGB_CARD_SELECTED       0x304880
#define RGB_CHOSEN              0x385090 // what is chosen in a part of the screen without the focus
#define RGB_WELL                0x101838
#define RGB_ACCENT              0x1888E0
#define RGB_PRESSED             0x3060C8
#define RGB_CYAN                0x48C8F8
#define RGB_WHITE               0xF8F8F8
#define RGB_TEXT                0xB8C8F0
#define RGB_DIM                 0x8090C0
#define RGB_DISABLED            0x485890
#define RGB_SIGNATURE           0xC8B0F8
#define RGB_GREEN               0x30B868
#define RGB_LIGHT_GREEN         0x70E8A0
#define RGB_YELLOW              0xF8C840
#define RGB_AMBER               0xC08818
#define RGB_RED                 0xE04848
#define RGB_LIGHT_RED           0xF89090
#define RGB_KEY                 0xE0E8F8
#define RGB_KEY_EDGE            0x7888B8
#define RGB_KEY_TEXT            0x182044

/// @brief Returns how much of a pixel (0-3) is inside of a round corner. The pixel is at (\p x, \p y) from the corner
///        of the rectangle.
static inline u32 uiStyle_getCornerLevel(u32 x, u32 y, u32 radius)
{
    // 4x4 points in the pixel, in eighths of a pixel from the center of the corner.
    u32 inside = 0;
    int limit = radius * 8;
    for (int i = 1; i < 8; i += 2)
    {
        for (int j = 1; j < 8; j += 2)
        {
            int dx = limit - (int)x * 8 - i;
            int dy = limit - (int)y * 8 - j;
            if (dx * dx + dy * dy <= limit * limit)
                inside++;
        }
    }
    return (inside * 3 + 8) / 16;
}
