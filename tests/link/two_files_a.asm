// Calls `helper` from another object file, then adds `shared` from a third.
.import helper
.import shared
stur x30, [sp, -8]
ldr x8, 8
b 12
.8byte 8
sub sp, sp, x8
ldr x5, 8
b 12
.8byte helper
blr x5                  // x0 = 40
ldr x5, 8
b 12
.8byte shared
ldur x1, [x5, 0]        // x1 = 2
add x0, x0, x1
add sp, sp, x8
ldur x30, [sp, -8]
br x30
