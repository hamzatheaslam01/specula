# 10 x 5 nested loop: a one-bit predictor misses twice per inner loop, two-bit once.
    li   s0, 10
    li   a0, 0
outer:
    li   s1, 5
inner:
    addi a0, a0, 1
    addi s1, s1, -1
    bnez s1, inner
    addi s0, s0, -1
    bnez s0, outer
    ebreak
