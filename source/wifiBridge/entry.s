// Header of the Wi-Fi bridge, its entry points and the switch between the stacks of the game and the worker.

.cpu arm7tdmi
.syntax unified

// Header (wifi_bridge_t). It must be at the start of the bridge.
.section ".header", "ax"
.arm
.global wifiBridge_header
wifiBridge_header:
    b wifiBridge_entry          // entry
    .word wifiKey_calculatePmk  // calculatePmk
    .word __bridge_size         // totalSize
    .word 0                     // pagesAddress
    .space 4 * 0x100            // realPages
    .space 4 * 0x100            // gamePages
    .space 3 * 84               // connections
    .space 8                    // macAddress

// The cheat engine runs this in every frame: void ()
wifiBridge_entry:
    ldr r12, =wifiBridge_update
    bx r12

.pool

.text
.arm

// void worker_switchStack(u32* savedStack, u32 newStack)
// Continues the code that was left by saving another stack.
.global worker_switchStack
.type worker_switchStack, %function
worker_switchStack:
    stmfd sp!, {r4-r11, lr}
    str sp, [r0]
    mov sp, r1
    ldmfd sp!, {r4-r11, lr}
    bx lr
