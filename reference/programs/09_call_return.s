# Recursive factorial by repeated addition: call, ret (jalr) and the stack.
    li   a0, 5
    call fact
    mv   s0, a0
    ebreak
fact:                       # a0 = n  ->  a0 = n!
    addi sp, sp, -8
    sw   ra, 4(sp)
    sw   a0, 0(sp)
    li   t0, 2
    blt  a0, t0, base
    addi a0, a0, -1
    call fact
    lw   t1, 0(sp)          # t1 = n, a0 = (n-1)!
    li   t2, 0
mul:
    add  t2, t2, a0
    addi t1, t1, -1
    bnez t1, mul
    mv   a0, t2
    j    done
base:
    li   a0, 1
done:
    lw   ra, 4(sp)
    addi sp, sp, 8
    ret
