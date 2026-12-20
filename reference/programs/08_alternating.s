# A branch that alternates taken / not taken: history predictors do badly.
    li   s0, 20
    li   a0, 0
loop:
    andi t0, s0, 1
    beqz t0, even
    addi a0, a0, 1
even:
    addi s0, s0, -1
    bnez s0, loop
    ebreak
