# Every register and immediate ALU operation, with signed and unsigned edge cases.
    li   t0, -7
    li   t1, 3
    add  s0, t0, t1
    sub  s1, t0, t1
    sll  s2, t0, t1
    slt  s3, t0, t1
    sltu s4, t0, t1
    xor  s5, t0, t1
    srl  s6, t0, t1
    sra  s7, t0, t1
    or   s8, t0, t1
    and  s9, t0, t1
    slti a0, t0, -6
    sltiu a1, t0, -6
    xori a2, t0, 0x55
    ori  a3, t0, 0x55
    andi a4, t0, 0x55
    slli a5, t0, 4
    srli a6, t0, 28
    srai a7, t0, 1
    lui  t2, 0xFFFFF
    auipc t3, 1
    li   t4, 0x12345FFF
    li   t5, 0x80000000
    sub  t6, zero, t5
    addi zero, t0, 5
    add  s10, zero, zero
    ebreak
