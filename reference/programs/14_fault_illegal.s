# 0xffffffff is not an instruction. t0 is written before the halt, t1 is not.
    li   t0, 1
    .word 0xffffffff
    li   t1, 2
    ebreak
