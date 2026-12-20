# A load followed at once by its consumer: one stall even with forwarding.
    .data
v:  .word 41
    .text
    la   a0, v
    lw   t0, 0(a0)
    addi t0, t0, 1
    sw   t0, 4(a0)
    lw   t1, 4(a0)
    nop
    add  t2, t1, t0
    ebreak
