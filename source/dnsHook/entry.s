// Entry points of the DNS hook and its header. The hook runs on the arm7, always in ARM state.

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

// The cheat engine runs this in every frame: void ()
dnsHook_entry:
    adr r0, dnsHook_header
    b dnsHook_update

// Called by the interrupt handler of the game for a word from the arm9: void (u32 tag, u32 data, u32 error)
dnsHook_callback:
    adr r3, dnsHook_header
    b dnsHook_receive
