#include "touchControl.h"
#include "cheatListView.h"
#include "descriptionView.h"
#include "menuFrame.h"
#include "menuLayout.h"
#include "menuState.h"
#include "menuTouch.h"
#include "numberEditor.h"
#include "searchView.h"

// The scrollbar can be touched from here to the right edge of the screen.
#define SCROLLBAR_TOUCH_X       (CONTENT_RIGHT + 1)
// A pen that moves this many pixels up or down scrolls the list instead of selecting a row.
#define TOUCH_SCROLL_DISTANCE   6
// Holding the pen on an entry of the list for this many frames opens its description.
#define TOUCH_HOLD_FRAMES       40

/// @brief The values of sTouchTarget.
enum
{
    TOUCH_NOTHING,
    TOUCH_BUTTON,
    TOUCH_SCROLLBAR,
    TOUCH_ROW,
    TOUCH_SCROLLING
};

// What the pen does since it went down: it holds buttons, moves the scrollbar, or is on the rows of the card.
static u32 sTouchTarget;
static u32 sTouchKeys; // the buttons to hold, or to press if the pen goes up on the same row
static int sTouchY;
static int sTouchTop; // the first visible row when the pen went down
static u32 sTouchFrames;

/// @brief Selects the given entry of the list or of the results.
static void setRowCursor(int cursor)
{
    if (gScreen == SCREEN_SEARCH_RESULTS)
        searchView_setResultCursor(cursor);
    else
        cheatListView_setCursor(cursor);
}

/// @brief Returns the first visible row of the open screen.
static u32 getTopRow(void)
{
    if (gScreen == SCREEN_SEARCH_RESULTS)
        return searchView_getResultTop();
    return gScreen == SCREEN_DESCRIPTION ? descriptionView_getTop() : cheatListView_getTop();
}

/// @brief Returns whether the open screen has a scrollbar.
static bool isScrollbarVisible(void)
{
    if (gScreen == SCREEN_DESCRIPTION)
        return descriptionView_getLastTop() != 0;
    return gScreen == SCREEN_LIST && cheatListView_hasScrollbar();
}

/// @brief Scrolls the open screen so that it starts at the given row, limited to its rows. The selected entry stays the
///        same as long as it is visible.
static void scrollRows(int top)
{
    if (gScreen == SCREEN_DESCRIPTION)
    {
        descriptionView_scroll(top);
        return;
    }
    bool results = gScreen == SCREEN_SEARCH_RESULTS;
    int cursor = results ? searchView_getResultCursor() : cheatListView_getCursor();
    int lastRow = (results ? RESULT_VISIBLE_ROWS : LIST_VISIBLE_ROWS) - 1;
    // Selecting the last and the first row that will be visible scrolls to them.
    setRowCursor(top + lastRow);
    setRowCursor(top);
    top = getTopRow();
    setRowCursor(cursor < top ? top : (cursor > top + lastRow ? top + lastRow : cursor));
}

/// @brief Moves the middle of the thumb of the scrollbar to the given height.
static void moveThumb(int y)
{
    bool description = gScreen == SCREEN_DESCRIPTION;
    int range = menuLayout_getThumbY(description ? CARD_ROWS : LIST_VISIBLE_ROWS, 1, 1) - FIRST_ROW_Y;
    int position = y - FIRST_ROW_Y - THUMB_HEIGHT / 2;
    if (position < 0)
        position = 0;
    else if (position > range)
        position = range;
    u32 last = description ? descriptionView_getLastTop() : cheatListView_getEntryCount() - 1;
    u32 row = divide(position * last + range / 2, range);
    if (description)
        descriptionView_scroll(row);
    else
        cheatListView_setCursor(row);
}

/// @brief Selects the row at the given position. Returns the button that a tap on the row presses, or 0 if there is no
///        row.
static u32 touchRow(u32 x, u32 y)
{
    if (y < FIRST_ROW_Y)
        return 0;
    switch (gScreen)
    {
        case SCREEN_LIST:           return cheatListView_touch(y);
        case SCREEN_SEARCH_OPTIONS: return searchView_touchOption(x, y);
        case SCREEN_SEARCH_RESULTS: return searchView_touchResult(x, y);
        default:                    return 0;
    }
}

/// @brief The pen went down.
static void startTouch(u32 x, u32 y)
{
    sTouchTarget = TOUCH_BUTTON;
    // A message is in front of the buttons.
    if (y >= CARD_BOTTOM && menuFrame_dismissMessage())
    {
        sTouchKeys = 0;
        return;
    }
    sTouchKeys = menuUi_getKeyAt(x, y);
    if (sTouchKeys != 0 || y >= CARD_BOTTOM)
        return;
    if (numberEditor_isOpen())
    {
        sTouchKeys = searchView_touchDigit(x, y);
        return;
    }
    if (isScrollbarVisible() && x >= SCROLLBAR_TOUCH_X)
    {
        sTouchTarget = TOUCH_SCROLLBAR;
        return;
    }
    sTouchTarget = TOUCH_ROW;
    sTouchKeys = touchRow(x, y);
    sTouchY = y;
    sTouchTop = getTopRow();
    sTouchFrames = 0;
}

/// @brief The pen is down on a row, or it scrolls the rows. Returns the buttons that it presses.
static u32 holdRow(int y)
{
    int distance = sTouchY - y;
    if (distance >= TOUCH_SCROLL_DISTANCE || distance <= -TOUCH_SCROLL_DISTANCE)
        sTouchTarget = TOUCH_SCROLLING;
    if (sTouchTarget == TOUCH_SCROLLING)
    {
        if (gScreen != SCREEN_SEARCH_OPTIONS)
        {
            // The rows follow the pen.
            int rows = divide(distance < 0 ? -distance : distance, ROW_HEIGHT);
            scrollRows(sTouchTop + (distance < 0 ? -rows : rows));
        }
        return 0;
    }
    if (++sTouchFrames != TOUCH_HOLD_FRAMES || sTouchKeys == 0 || gScreen != SCREEN_LIST)
        return 0;
    sTouchTarget = TOUCH_NOTHING;
    return KEY_SELECT;
}

u32 touchControl_update(void)
{
    const touch_input_t* touch = menuTouch_update();
    if (touch->pressed)
        startTouch(touch->x, touch->y);
    u32 keys = 0;
    if (touch->down)
    {
        if (sTouchTarget == TOUCH_BUTTON)
            keys = sTouchKeys;
        else if (sTouchTarget == TOUCH_SCROLLBAR)
            moveThumb(touch->y);
        else if (sTouchTarget != TOUCH_NOTHING)
            keys = holdRow(touch->y);
    }
    else if (touch->released)
    {
        if (sTouchTarget == TOUCH_ROW)
            keys = sTouchKeys;
        sTouchTarget = TOUCH_NOTHING;
    }
    return keys;
}
