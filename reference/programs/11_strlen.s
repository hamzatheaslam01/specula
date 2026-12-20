# Length of a NUL-terminated string.
    .data
s:  .asciz "SPECULA, riscv\n"
    .text
    la   a0, s
    mv   t0, a0
next:
    lbu  t1, 0(t0)
    beqz t1, end
    addi t0, t0, 1
    j    next
end:
    sub  a0, t0, a0
    ebreak
