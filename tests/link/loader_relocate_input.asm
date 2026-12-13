b skip
changeMe:
.8byte 0
skip:
ldr x1, 8
b 12
.8byte 241
ldr x4, 8
b 12
.8byte changeMe
stur x1, [x4, 0] // store 241 at changeMe
br x30
