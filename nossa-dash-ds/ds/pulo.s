// Tudo aqui roda sem pilha e fora da memória principal, que está sendo trocada.
    .syntax unified
    .cpu arm946e-s
    .arm

// ---- ARM7, em 0x06000000 (banco C da memória de vídeo) ----

    .section .rodata.pulo, "a"
    .balign 4
    .global pulo_arm7, pulo_arm7_end, pulo_arm9, pulo_arm9_end
pulo_arm7:
    mov     r12, #0x04000000
    mov     r0, #0
    str     r0, [r12, #0x208]       // sem interrupções
    str     r0, [r12, #0x210]
    mvn     r1, #0
    str     r1, [r12, #0x214]
    // som, cópias e relógios parados
    add     r2, r12, #0x400
    mov     r3, #16
1:  str     r0, [r2], #16
    subs    r3, r3, #1
    bne     1b
    add     r2, r12, #0x500
    strh    r0, [r2]
    str     r0, [r12, #0xB8]
    str     r0, [r12, #0xC4]
    str     r0, [r12, #0xD0]
    str     r0, [r12, #0xDC]
    add     r2, r12, #0x100
    str     r0, [r2, #0]
    str     r0, [r2, #4]
    str     r0, [r2, #8]
    str     r0, [r2, #12]
    // fila entre os processadores vazia
    add     r2, r12, #0x180
    ldr     r1, =0xC408
    strh    r1, [r2, #4]
    add     r3, r12, #0x00100000
2:  ldrh    r1, [r2, #4]
    tst     r1, #0x100
    ldreq   r1, [r3]
    beq     2b
    ldr     r1, =0x4008
    strh    r1, [r2, #4]
    strh    r0, [r2, #4]
    // a parte do ARM7
    adr     r4, pulo_arm7_end
    ldmia   r4, {r5, r6, r7, r8}    // entrada, de, para, bytes
    cmp     r8, #0
    beq     4f
3:  ldr     r1, [r6], #4
    str     r1, [r7], #4
    subs    r8, r8, #4
    bne     3b
4:  mov     r1, #0x500
    strh    r1, [r2]                // pronto; espera o ARM9 terminar
5:  ldrh    r1, [r2]
    and     r1, r1, #15
    cmp     r1, #5
    bne     5b
    strh    r0, [r2]
6:  ldrh    r1, [r2]
    tst     r1, #15
    bne     6b
    bx      r5
    .pool
    .balign 4
pulo_arm7_end:

// ---- ARM9, em 0x06860000 (banco D) ----

pulo_arm9:
    mov     r12, #0x04000000
    mov     r0, #0
    str     r0, [r12]               // telas apagadas enquanto troca
    add     r2, r12, #0x1000
    str     r0, [r2]
    str     r0, [r12, #0x208]
    str     r0, [r12, #0x210]
    str     r0, [r12, #0xB8]
    str     r0, [r12, #0xC4]
    str     r0, [r12, #0xD0]
    str     r0, [r12, #0xDC]
    add     r2, r12, #0x100
    str     r0, [r2, #0]
    str     r0, [r2, #4]
    str     r0, [r2, #8]
    str     r0, [r2, #12]
    add     r2, r12, #0x180
    ldr     r1, =0xC408
    strh    r1, [r2, #4]
    add     r3, r12, #0x00100000
2:  ldrh    r1, [r2, #4]
    tst     r1, #0x100
    ldreq   r1, [r3]
    beq     2b
    ldr     r1, =0x4008
    strh    r1, [r2, #4]
    strh    r0, [r2, #4]
5:  ldrh    r1, [r2]                // o ARM7 já pegou a parte dele
    and     r1, r1, #15
    cmp     r1, #5
    bne     5b
    adr     r4, pulo_arm9_end
    ldr     r11, [r4], #4           // entrada
    mov     r10, #5                 // MOVES
6:  ldmia   r4!, {r6, r7, r8}       // de, para, bytes
    cmp     r8, #0
    beq     9f
    cmp     r6, r7
    bhs     7f
    add     r6, r6, r8              // o destino está na frente: de trás para a frente
    add     r7, r7, r8
8:  ldr     r1, [r6, #-4]!
    str     r1, [r7, #-4]!
    subs    r8, r8, #4
    bne     8b
    b       9f
7:  ldr     r1, [r6], #4
    str     r1, [r7], #4
    subs    r8, r8, #4
    bne     7b
9:  subs    r10, r10, #1
    bne     6b
    mvn     r1, #0
    str     r1, [r12, #0x214]
    mov     r1, #0x500
    strh    r1, [r2]
1:  ldrh    r1, [r2]
    tst     r1, #15
    bne     1b
    strh    r0, [r2]
    mov     r1, #0x4000             // o ARM7 sai da memória de vídeo antes de ela mudar de dono
3:  subs    r1, r1, #1
    bne     3b
    bx      r11
    .pool
    .balign 4
pulo_arm9_end:

// ---- pular(j): prepara a memória de vídeo, reinicia o ARM7 e entra em pulo_arm9 ----

    .section .text.pular, "ax"
    .balign 4
    .global pular, pular_end
    .type pular, %function
pular:
    mov     r12, #0x04000000
    mov     r1, #0
    str     r1, [r12, #0x208]
    mov     r9, r0
    add     r3, r12, #0x240
    mov     r1, #0x80               // bancos C e D na mão do ARM9
    strb    r1, [r3, #2]
    strb    r1, [r3, #3]
    mov     r1, #3
    strb    r1, [r3, #7]            // a memória dividida é toda do ARM7
    // stub7 e os parâmetros dele
    ldr     r4, [r9, #84]
    ldr     r5, [r9, #92]
    ldr     r6, =0x06840000
1:  ldr     r1, [r4], #4
    str     r1, [r6], #4
    subs    r5, r5, #4
    bne     1b
    ldr     r1, [r9, #4]
    str     r1, [r6], #4
    add     r4, r9, #8
    ldmia   r4!, {r1, r2, r5}
    stmia   r6!, {r1, r2, r5}
    // stub9: r4 já está nos moves
    ldr     r7, [r9, #80]
    ldr     r5, [r9, #88]
    ldr     r6, =0x06860000
2:  ldr     r1, [r7], #4
    str     r1, [r6], #4
    subs    r5, r5, #4
    bne     2b
    ldr     r1, [r9, #0]
    str     r1, [r6], #4
    mov     r5, #15                 // MOVES * 3
3:  ldr     r1, [r4], #4
    str     r1, [r6], #4
    subs    r5, r5, #1
    bne     3b
    mov     r1, #0x82               // banco C para o ARM7, em 0x06000000
    strb    r1, [r3, #2]
    ldr     r1, =0xE880             // os dois slots para o ARM7, como o console liga
    ldr     r2, =0x04000204
    strh    r1, [r2]
    // o ARM7 reinicia em 0x06000000
    ldr     r2, =0x02FFFE34
    mov     r1, #0x06000000
    str     r1, [r2]
    mov     r1, #0
    mcr     p15, 0, r1, c7, c10, 4
    ldr     r1, =0x0C04000C
    str     r1, [r12, #0x188]
    add     r2, r12, #0x180
4:  ldrh    r1, [r2]
    and     r1, r1, #15
    cmp     r1, #1
    bne     4b
    mov     r1, #0x100
    strh    r1, [r2]
5:  ldrh    r1, [r2]
    tst     r1, #15
    bne     5b
    mov     r1, #0
    strh    r1, [r2]
    // sem cache, sem proteção e sem as memórias internas, como o console liga
    ldr     r1, =0x2078
    mcr     p15, 0, r1, c1, c0, 0
    mov     r1, #0
    mcr     p15, 0, r1, c7, c5, 0
    mcr     p15, 0, r1, c7, c6, 0
    mcr     p15, 0, r1, c7, c10, 4
    ldr     r1, =0x06860000
    bx      r1
    .pool
    .balign 4
pular_end:

// o maior driver de cartão que existe tem 32 KB
    .global __dldi_size
    .equ __dldi_size, 32768
