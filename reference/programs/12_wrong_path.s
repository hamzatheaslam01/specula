# Instructions fetched down the wrong path must leave no trace.
    .data
m:  .word 7
    .text
    la   a0, m
    li   t0, 1
    bnez t0, good           # always taken
    sw   zero, 0(a0)        # must never reach memory
    ebreak                  # must never halt
good:
    beqz t0, bad            # never taken
    addi t1, t0, 1
    lw   t2, 0(a0)
    ebreak
bad:
    li   t1, 99
    sw   t1, 0(a0)
    ebreak
