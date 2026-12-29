#pragma once
#include <nds/ndstypes.h>
#include "ParasiteDefinitions.h"

// Hotkey editor of the status screen: the input state machine that changes the combination that opens the in-game cheat
// menu. Pressing Start on the status screen opens it; the ARM7 part saves the chosen combination (see
// arm7/source/loader/HotkeySettings.h). The status screen draws the editor from its state (see hotkeyEditorView.h).

/// @brief State of the hotkey editor, updated once per frame with \see Update. All fields are words, since the
///        variables of the ARM9 part are in VRAM, which ignores 8-bit writes.
struct HotkeyEditor
{
    /// @brief The editor states. The underlying type is u32, since the ARM toolchain uses short enums, which would be
    ///        stored with 8-bit writes.
    enum State : u32
    {
        IDLE,       ///< The editor is closed.
        CAPTURE,    ///< Buttons are added to and removed from \see candidate.
        SAVING,     ///< The ARM7 part saves \see candidate.
        SAVED,      ///< The combination is saved; A closes the editor.
        FAILED,     ///< The save failed; the combination can be changed and saved again.
        RETURNING   ///< The status screen is shown again, and the editor closes once all buttons are released.
    };
    static_assert(sizeof(State) == sizeof(u32), "Editor state must support word writes to VRAM");

    /// @brief Frames that Start must be held alone to save.
    static constexpr u32 SAVE_HOLD_FRAMES = 60;

    /// @brief Frames that X is held before the time until the reset is shown.
    static constexpr u32 PRESS_FRAMES = 30;

    /// @brief Frames that X must be held alone to restore the default combination.
    static constexpr u32 RESET_HOLD_FRAMES = 180;

    State state;
    u32 candidate;      ///< The combination being edited.
    u32 previousKeys = CHEAT_MENU_KEY_MASK; ///< The buttons of the previous frame. A button that is still held from
                                            ///< the launcher does not count as pressed.
    u32 previousX;      ///< Nonzero if X was held in the previous frame.
    u32 framesX;        ///< Frames that X has been held, or 0 if it was pressed before the editor opened.
    u32 requested;      ///< Nonzero once the editor was requested; it opens once the game is prepared.
    u32 startFrames;    ///< Frames that Start has been held alone.
    u32 startPending;   ///< Nonzero if Start was pressed in the editor and its release toggles it in \see candidate.
    u32 resetAfterSave; ///< Nonzero if the save in progress restores the default combination.

    /// @brief Returns the whole seconds left until the default combination is restored, or 0 if X is not held or was
    ///        only just pressed.
    u32 ResetSeconds() const
    {
        return framesX > PRESS_FRAMES ? (RESET_HOLD_FRAMES - framesX + 59) / 60 : 0;
    }

    /// @brief Opens the editor, if the game has the cheat menu. Buttons that are still held do nothing until they are
    ///        pressed again.
    void Open(const parasite_mailbox_t* box)
    {
        requested = 0;
        if (!box->installCheatMenu)
            return;
        candidate = 0;
        resetAfterSave = 0;
        state = CAPTURE;
    }

    /// @brief Closes the editor without changing the saved combination.
    void Close()
    {
        state = IDLE;
        framesX = 0;
        requested = 0;
        resetAfterSave = 0;
        startFrames = 0;
        startPending = 0;
    }

    /// @brief Requests the ARM7 part to save \see candidate.
    void Save(parasite_mailbox_t* box)
    {
        box->requestedHotkey = candidate;
        box->hotkeyStatus = PARASITE_SAVE_REQUESTED;
        startFrames = 0;
        startPending = 0;
        framesX = 0;
        state = SAVING;
    }

    /// @brief Restores the default combination and closes the editor.
    void Reset(parasite_mailbox_t* box)
    {
        candidate = CHEAT_MENU_DEFAULT_HOTKEY;
        resetAfterSave = 1;
        Save(box);
    }

    /// @brief Advances the editor by one frame.
    /// @param keys The buttons that are held (KEYINPUT bits, set when pressed).
    /// @param box The mailbox, for the progress of the parasite and the save request.
    void Update(u32 keys, parasite_mailbox_t* box)
    {
        u32 pressed = keys & ~previousKeys;
        u32 heldX = box->heldKeyX;
        bool releasedX = !heldX && framesX;
        bool gestures = state != IDLE && state != SAVING && state != RETURNING;
        if (!heldX || !gestures)
            framesX = 0;
        else if (framesX || !previousX)
            framesX++;
        previousX = heldX;
        // X cannot be part of a combination, unlike all buttons of KEYINPUT. Releasing it leaves the editor without
        // saving; continuing to hold it restores the default combination.
        if (gestures && releasedX)
        {
            state = RETURNING;
            previousKeys = keys;
            return;
        }
        if (gestures && framesX)
        {
            // Any other button restarts the time.
            if (keys != 0)
                framesX = 1;
            if (framesX == RESET_HOLD_FRAMES)
            {
                Reset(box);
                previousKeys = keys;
                return;
            }
        }
        switch (state)
        {
            case IDLE:
                break;
            case CAPTURE:
            case FAILED:
                // Every button except Start toggles its selection, including A and B, which have no other function
                // here.
                if (pressed & ~CHEAT_MENU_KEY_START)
                {
                    candidate ^= pressed & ~CHEAT_MENU_KEY_START;
                    resetAfterSave = 0;
                    state = CAPTURE;
                }
                // A short Start press selects Start. Holding it alone saves without adding it to the combination.
                if (pressed & CHEAT_MENU_KEY_START)
                    startPending = 1;
                if (!(keys & CHEAT_MENU_KEY_START) && (previousKeys & CHEAT_MENU_KEY_START) && startPending)
                {
                    candidate ^= CHEAT_MENU_KEY_START;
                    startPending = 0;
                    resetAfterSave = 0;
                    state = CAPTURE;
                }
                if (keys == CHEAT_MENU_KEY_START && startPending)
                {
                    if (startFrames < SAVE_HOLD_FRAMES)
                        startFrames++;
                    if (startFrames == SAVE_HOLD_FRAMES && cheatMenuHotkey_isValid(candidate))
                        Save(box);
                }
                else
                    startFrames = 0;
                break;
            case SAVING:
                if (box->hotkeyStatus == PARASITE_SAVE_DONE)
                    state = resetAfterSave ? RETURNING : SAVED;
                else if (box->hotkeyStatus == PARASITE_SAVE_FAILED)
                    state = FAILED;
                break;
            case SAVED:
                // Until A is released, it is shown as pressed.
                if (previousKeys & ~keys & CHEAT_MENU_KEY_A)
                    state = RETURNING;
                break;
            case RETURNING:
                if (keys == 0 && !heldX)
                    Close();
                break;
        }
        previousKeys = keys;
    }
};
