#pragma once
#include <nds/ndstypes.h>
#include <stdbool.h>

// The touch screen, which only the arm7 can read (see touchReader.h), as the arm9 gets it: on the status screen through
// the mailbox, and in the in-game menu through the touch hook. The hook is a small arm7 program in the cheat list (see
// touchHook/touchHook.c). The parasite adds it after the DLDI driver of the resident part, and the marker cheat runs it
// in every frame (cheat_menu_list_header_t::touchCall).

/// @brief The state of the touch screen: the position of the pen in pixels and whether it is down. The state is 0 until
///        the arm7 has read the touch screen for the first time.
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

/// @brief Header of the touch hook. The hook is position independent.
typedef struct
{
    /// @brief The first instruction (read-only). The marker cheat jumps to it.
    u32 entry;

    /// @brief Size of the hook in memory (read-only).
    u32 totalSize;

    /// @brief The calibration of the console (set by the parasite).
    touch_calibration_t calibration;

    /// @brief Whether the hook reads the touch screen, and in which mode the console runs the game (set by the in-game
    ///        menu, \see TOUCH_HOOK_OFF).
    vu32 mode;

    /// @brief The state of the touch screen (set by the hook in every frame).
    vu32 state;
} touch_hook_t;

/// @brief Values of touch_hook_t::mode.
#define TOUCH_HOOK_OFF                  0
#define TOUCH_HOOK_DS_MODE              1
#define TOUCH_HOOK_DSI_MODE             2

/// @brief What the user does with the pen. All fields are words, since the variables of the arm9 part are in VRAM,
///        which ignores 8-bit writes.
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
///        touch screen can lose a light touch for a moment.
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
