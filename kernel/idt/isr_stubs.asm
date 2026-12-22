[BITS 64]

extern isr_handler
extern irq_dispatch

global isr0,  isr1,  isr2,  isr3,  isr4,  isr5,  isr6,  isr7
global isr8,  isr9,  isr10, isr11, isr12, isr13, isr14, isr15
global isr16, isr17, isr18, isr19, isr20, isr21, isr22, isr23
global isr24, isr25, isr26, isr27, isr28, isr29, isr30, isr31
global isr_common
global irq0,  irq1,  irq2,  irq3,  irq4,  irq5,  irq6,  irq7
global irq8,  irq9,  irq10, irq11, irq12, irq13, irq14, irq15

section .text

isr0:  push 0 
       push 0 
       jmp isr_common

isr1:  push 0
       push 1
       jmp isr_common

isr2:  push 0
       push 2
       jmp isr_common

isr3:  push 0
       push 3
       jmp isr_common

isr4:  push 0
       push 4
       jmp isr_common

isr5:  push 0
       push 5
       jmp isr_common

isr6:  push 0
       push 6
       jmp isr_common

isr7:  push 0
       push 7
       jmp isr_common

isr8:  
       push 8
       jmp isr_common

isr9:  push 0
       push 9
       jmp isr_common

isr10: push 10
       jmp isr_common

isr11: push 11
       jmp isr_common

isr12: push 12
       jmp isr_common

isr13: push 13
       jmp isr_common

isr14: push 14
       jmp isr_common

isr15: push 0
       push 15
       jmp isr_common

isr16: push 0
       push 16
       jmp isr_common

isr17: push 17
       jmp isr_common

isr18: push 0
       push 18
       jmp isr_common

isr19: push 0
       push 19
       jmp isr_common

isr20: push 0
       push 20
       jmp isr_common

isr21: push 21
       jmp isr_common

isr22: push 0
       push 22
       jmp isr_common

isr23: push 0
       push 23
       jmp isr_common

isr24: push 0
       push 24
       jmp isr_common

isr25: push 0
       push 25
       jmp isr_common

isr26: push 0
       push 26
       jmp isr_common

isr27: push 0
       push 27
       jmp isr_common

isr28: push 0
       push 28
       jmp isr_common

isr29: push 29
       jmp isr_common

isr30: push 30
       jmp isr_common

isr31: push 0
       push 31
       jmp isr_common

isr_common:
    push rax
    push rbx
    push rcx
    push rdx
    push rsi
    push rdi
    push rbp
    push r8
    push r9
    push r10
    push r11
    push r12
    push r13
    push r14
    push r15

    cld
    mov rdi, rsp     

    call isr_handler  

    pop r15
    pop r14
    pop r13
    pop r12
    pop r11
    pop r10
    pop r9
    pop r8
    pop rbp
    pop rdi
    pop rsi
    pop rdx
    pop rcx
    pop rbx
    pop rax
    add rsp, 16

    iretq

%macro IRQ_STUB 1
irq%1:
    push 0
    push %1
    jmp irq_common
%endmacro

IRQ_STUB 0
IRQ_STUB 1
IRQ_STUB 2
IRQ_STUB 3
IRQ_STUB 4
IRQ_STUB 5
IRQ_STUB 6
IRQ_STUB 7
IRQ_STUB 8
IRQ_STUB 9
IRQ_STUB 10
IRQ_STUB 11
IRQ_STUB 12
IRQ_STUB 13
IRQ_STUB 14
IRQ_STUB 15

irq_common:
    push rax
    push rbx
    push rcx
    push rdx
    push rsi
    push rdi
    push rbp
    push r8
    push r9
    push r10
    push r11
    push r12
    push r13
    push r14
    push r15

    cld
    mov rdi, [rsp + 15 * 8]

    call irq_dispatch

    pop r15
    pop r14
    pop r13
    pop r12
    pop r11
    pop r10
    pop r9
    pop r8
    pop rbp
    pop rdi
    pop rsi
    pop rdx
    pop rcx
    pop rbx
    pop rax
    add rsp, 16

    iretq
