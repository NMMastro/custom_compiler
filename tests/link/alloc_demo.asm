// Exercises the runtime's allocation library through our linker:
// init, new long[3], store 7 8 9, sum them, print the sum, delete, return sum.
.import init
.import new
.import delete
.import print

stur x30, [sp, -8]
ldr x8, 8
b 12
.8byte 8
sub sp, sp, x8

sub x1, x1, x1          // no input array
ldr x5, 8
b 12
.8byte init
blr x5

ldr x0, 8               // new long[3]
b 12
.8byte 3
ldr x5, 8
b 12
.8byte new
blr x5
add x9, x0, xzr         // x9 = block

ldr x1, 8
b 12
.8byte 7
stur x1, [x9, 0]
ldr x1, 8
b 12
.8byte 8
stur x1, [x9, 8]
ldr x1, 8
b 12
.8byte 9
stur x1, [x9, 16]

ldur x0, [x9, 0]
ldur x1, [x9, 8]
add x0, x0, x1
ldur x1, [x9, 16]
add x0, x0, x1          // x0 = 24

ldr x5, 8
b 12
.8byte print
blr x5

add x10, x0, xzr
add x0, x9, xzr         // delete block
ldr x5, 8
b 12
.8byte delete
blr x5
add x0, x10, xzr

add sp, sp, x8
ldur x30, [sp, -8]
br x30
