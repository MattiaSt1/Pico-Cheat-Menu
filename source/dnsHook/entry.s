// Entry points of the DNS hook and its header. The hook runs on the arm7. It is entered in ARM state, but its functions
// run in Thumb state, since their code is smaller.

.cpu arm7tdmi
.syntax unified

// Header (dns_hook_t). It must be at the start of the blob, which is linked at address 0, so the symbol addresses below
// are offsets from the start of the blob.
.section ".header", "ax"
.arm
.global dnsHook_header
.hidden dnsHook_header
dnsHook_header:
    b dnsHook_entry             // entry
    .word dnsHook_callback      // callbackOffset
    .word __blob_end            // totalSize
    .word 0                     // dns
    .word 0                     // pagesAddress
    .word 0                     // pageCount
    .word 0                     // connectionPages
    .word 0                     // pagesSize
    .space 6 * 8                // consoleDns[WIFI_SETTINGS_MAX_CONNECTIONS]

// The cheat engine runs this in every frame: void ()
dnsHook_entry:
    adr r0, dnsHook_header
    ldr r12, updateOffset
1:
    add r12, pc, r12
    bx r12

updateOffset:
    .word dnsHook_update - (1b + 8)

// Called by the interrupt handler of the game for a word from the arm9: void (u32 tag, u32 data, u32 error)
dnsHook_callback:
    adr r3, dnsHook_header
    ldr r12, receiveOffset
1:
    add r12, pc, r12
    bx r12

receiveOffset:
    .word dnsHook_receive - (1b + 8)

.text
.thumb

// void dnsHook_call(u32 tag, u32 data, u32 error, callback_t callback)
// Calls a function of the game, which can be in ARM or Thumb state.
.global dnsHook_call
.hidden dnsHook_call
.type dnsHook_call, %function
dnsHook_call:
    bx r3

