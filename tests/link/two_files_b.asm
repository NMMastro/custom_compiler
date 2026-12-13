.export helper
.import shared
local: .8byte 39
helper:
ldr x2, 8
b 12
.8byte local            // relocated: must still point at 39 after linking
ldur x0, [x2, 0]
ldr x2, 8
b 12
.8byte shared
ldur x1, [x2, 0]
add x0, x0, x1
sub x0, x0, x1
ldr x2, 8
b 12
.8byte 1
add x0, x0, x2          // 40
br x30
