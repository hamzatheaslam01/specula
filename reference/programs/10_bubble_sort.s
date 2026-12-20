# Sort eight signed words in place.
    .data
arr: .word 5, -3, 9, 0, 12, -8, 7, 1
    .text
    la   s0, arr
    li   s1, 7              # passes left
pass:
    mv   t0, s0
    mv   t1, s1
step:
    lw   t2, 0(t0)
    lw   t3, 4(t0)
    ble  t2, t3, keep
    sw   t3, 0(t0)
    sw   t2, 4(t0)
keep:
    addi t0, t0, 4
    addi t1, t1, -1
    bnez t1, step
    addi s1, s1, -1
    bnez s1, pass
    ebreak
