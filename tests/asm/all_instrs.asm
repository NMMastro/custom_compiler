// Every instruction form in the subset, with edge-case operands.
// Expected encoding in all_instrs.hex was computed independently from the
// bit patterns in docs/ARM64.md (see gen_expected.py).
add x0, x1, x2
add sp, sp, x1
sub x30, x29, xzr
mul x3, x4, x5
smulh x6, x7, x8
umulh x9, x10, x11
sdiv x12, x13, x14
udiv x15, x16, x17
cmp x1, x2
cmp sp, xzr
br x30
blr x5
ldur x0, [x1, 0]
ldur x2, [sp, -8]
stur x3, [x4, 255]
stur x5, [x6, -256]
ldr x7, 8
ldr x8, -4
ldr x9, 1048572
ldr x10, -1048576
b 12
b -8
b 134217724
b -134217728
b.eq 0
b.ne 4
b.hs 8
b.lo -4
b.hi 1048572
b.ls -1048576
b.ge 16
b.lt -16
b.gt 20
b.le -20
loop: b loop
b.eq loop
ldr x1, data
b end
data: .8byte 0xdeadbeefcafebabe
.8byte -1
.8byte 0
.8byte 9223372036854775807
.8byte -9223372036854775808
.8byte 0x0
.8byte loop
end: br x30
