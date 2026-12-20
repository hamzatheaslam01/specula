# Precise fault: the store before the bad load happens, the store after does not.
    .data
m:  .word 0, 0
    .text
    la   a0, m
    li   t0, 5
    sw   t0, 0(a0)
    lw   t1, 2(a0)          # faults here
    sw   t0, 4(a0)
    ebreak
