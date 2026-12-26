// Entry point of the touch hook and its header. The hook runs on the arm7. It is entered in ARM state, but its functions
// run in Thumb state, since their code is smaller.

.cpu arm7tdmi
.syntax unified

// Header (touch_hook_t). It must be at the start of the blob, which is linked at address 0, so the symbol addresses
// below are offsets from the start of the blob.
.section ".header", "ax"
.arm
.global touchHook_header
.hidden touchHook_header
touchHook_header:
    b touchHook_entry           // entry
    .word __blob_end            // totalSize
    .space 4 * 4                // calibration
    .word 0                     // dsiMode
    .word 0                     // state

// The cheat engine runs this in every frame: void ()
touchHook_entry:
    adr r0, touchHook_header
    ldr r12, updateOffset
1:
    add r12, pc, r12
    bx r12

updateOffset:
    .word touchHook_update - (1b + 8)
