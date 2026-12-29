#pragma once
#include <nds/ndstypes.h>
#include <stdbool.h>

// The state of the touch screen, in the form in which the ARM7 passes it to the status screen through the mailbox. Only
// the ARM7 can read the touch screen (see touchReader.h).

/// @brief The state of the touch screen: the position of the pen in pixels and whether it is down. The state is 0 until
///        the ARM7 has read the touch screen for the first time.
#define TOUCH_STATE_READ                (1u << 30)
#define TOUCH_STATE_DOWN                (1u << 31)
#define TOUCH_STATE(x, y)               (TOUCH_STATE_READ | TOUCH_STATE_DOWN | ((y) << 8) | (x))
#define TOUCH_STATE_X(state)            ((state) & 0xFF)
#define TOUCH_STATE_Y(state)            (((state) >> 8) & 0xFF)

/// @brief Converts what the touch screen measures to pixels: (measured * scale + offset) >> 16.
typedef struct
{
    int scaleX;
    int offsetX;
    int scaleY;
    int offsetY;
} touch_calibration_t;

/// @brief The input with the pen. All fields are words, since the variables of the ARM9 part are in VRAM, which ignores
///        8-bit writes.
typedef struct
{
    u32 ready;      // the pen was up since the start: a pen that is still down from before is ignored
    u32 down;
    u32 pressed;    // the pen went down in this frame
    u32 released;   // the pen went up in this frame
    u32 lifted;     // the pen was up in the last state
    u32 x;          // the position, also right after the pen went up
    u32 y;
} touch_input_t;

/// @brief Updates \p input with the state of the current frame. The pen only counts as up after two frames, since the
///        touch screen can briefly lose a light touch.
static inline void touch_updateInput(touch_input_t* input, u32 state)
{
    bool down = state & TOUCH_STATE_DOWN;
    if (!down && (state & TOUCH_STATE_READ))
        input->ready = true;
    down = down && input->ready;
    input->pressed = down && !input->down;
    input->released = !down && input->down && input->lifted;
    input->down = down || (input->down && !input->released);
    input->lifted = !down;
    if (down)
    {
        input->x = TOUCH_STATE_X(state);
        input->y = TOUCH_STATE_Y(state);
    }
}
