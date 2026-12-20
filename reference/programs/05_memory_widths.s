# Little-endian bytes and halves, sign and zero extension, partial stores.
    .data
w1: .word 0x80FF7F01
buf: .space 8
    .text
    la   a0, w1
    lb   t0, 0(a0)
    lb   t1, 2(a0)
    lbu  t2, 2(a0)
    lh   t3, 2(a0)
    lhu  t4, 2(a0)
    lh   t5, 0(a0)
    la   a1, buf
    li   t6, 0x11223344
    sw   t6, 0(a1)
    sb   t0, 1(a1)
    sh   t3, 2(a1)
    lw   s0, 0(a1)
    ebreak
