# sum = 1 + 2 + ... + 10. One backward branch, taken 9 times out of 10.
    li   t0, 10
    li   a0, 0
loop:
    add  a0, a0, t0
    addi t0, t0, -1
    bnez t0, loop
    ebreak
