# Every instruction needs the previous result (back-to-back RAW).
    li   t0, 1
    add  t1, t0, t0
    add  t2, t1, t1
    add  t3, t2, t2
    ebreak
