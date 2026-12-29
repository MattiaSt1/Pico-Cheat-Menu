#pragma once
#include <nds/ndstypes.h>
#include "touchAreas.h"
#include "widgets.h"

// The bands at the top and at the bottom of the screens. Both screens have the same header with a title. The footer of
// the bottom screen shows the commit of the build and the version of the parasite.

/// @brief The height of the header with the line at its bottom.
#define HEADER_HEIGHT           27

/// @brief Where small text is in the header, next to the large text of the title.
#define HEADER_TEXT_Y           10

/// @brief The space between the texts in a band and the edge of the screen.
#define BAND_MARGIN             10

/// @brief Where the first card of a screen starts. The space to the header is the same as below the start bar.
#define CONTENT_Y               (HEADER_HEIGHT + 8)

/// @brief Where the footer of the bottom screen starts.
#define FOOTER_Y                173

/// @brief Draws the header of a screen with its title at the left.
void screenBands_drawHeader(ui_canvas_t canvas, const char* title);

/// @brief Draws small text at the right end of the header.
void screenBands_drawHeaderText(ui_canvas_t canvas, const char* text, u32 rgb);

/// @brief Draws a valid time (\see CLOCK_TIME) in a frame at the right end of the header. Every digit has a fixed
///        position.
/// @return Where the frame starts.
u32 screenBands_drawHeaderClock(ui_canvas_t canvas, u32 time);

/// @brief Draws a button of the console with its function at the right end of the header of the bottom screen, or at
///        the left end instead of a title. The pen can also touch it.
void screenBands_drawHeaderButton(const char* key, const char* text, TouchAction action, bool pressed,
    bool selected = false, bool atLeft = false);

/// @brief Draws the footer of the bottom screen.
void screenBands_drawFooter();
