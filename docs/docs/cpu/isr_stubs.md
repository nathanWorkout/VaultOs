---
sidebar_position: 8
title: ISR Stubs
---

# ISR Stubs

## Rôle

Fournit les points d'entrée assembleur pour les 32 exceptions CPU et les IRQ matériels. Chaque stub est une fonction appelée directement par le CPU lors d'une interruption, c'est le premier code qui s'exécute avant que le contrôle passe au handler C.

## Fichier source

- `isr_stubs.asm`

## Fonctionnement

### Le problème de l'error code

Certaines exceptions CPU poussent automatiquement un error code sur la stack avant d'appeler le handler, d'autres non. Pour que `isr_common` reçoive une stack identique dans tous les cas, les exceptions sans error code en poussent un factice à 0.

```nasm
isr0:  push 0   ; error code factice
       push 0   ; numéro d'exception
       jmp isr_common

isr8:           ; le CPU pousse déjà un error code
       push 8   ; numéro d'exception
       jmp isr_common
```

Les exceptions qui poussent un error code réel sont : 8 (Double Fault), 10, 11, 12, 13 (General Protection Fault), 14 (Page Fault), 17, 21, 29, 30. Toutes les autres poussent `0` en premier.

### isr_common

```nasm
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
    ...
    pop rax
    add rsp, 16

    iretq
```

Tous les stubs convergent vers `isr_common`. Il sauvegarde les 15 registres généraux sur la stack, puis passe `rsp` dans `rdi`, premier argument de la convention d'appel System V. `isr_handler` reçoit donc un pointeur vers le sommet de la stack, qui correspond exactement à la structure `interrupt_frame_t` définie dans [`isr.c`](./isr).

`cld` remet le flag direction à 0 avant l'appel C. La convention System V exige que `DF` soit à 0 à l'entrée d'une fonction, le CPU ne le garantit pas en entrant dans un handler.

Au retour, les registres sont restaurés dans l'ordre inverse. `add rsp, 16` saute par-dessus les deux valeurs poussées par le stub (error code et numéro d'exception), elles ont servi, elles ne font pas partie du contexte à restaurer.

#### iretq

`iret` seul est encodé en 32 bits par NASM même en mode 64 bits, il dépilerait `rip`, `cs` et `rflags` sur 32 bits et corromprait la stack. `iretq` est la version 64 bits.

### IRQ matériels

Les 16 IRQ (0 à 15) suivent la même mécanique que les exceptions. Chaque stub est généré par une macro : il pousse un error code factice et le numéro d'IRQ, puis saute sur `irq_common`.

```nasm
%macro IRQ_STUB 1
irq%1:
    push 0
    push %1
    jmp irq_common
%endmacro
```

`irq_common` sauvegarde les registres comme `isr_common`, fait `cld`, puis appelle `irq_dispatch` avec le numéro d'IRQ dans `rdi`, avant de restaurer et de finir par `iretq`.

L'EOI (End Of Interrupt) n'est plus envoyé depuis les stubs : `irq_dispatch` (dans `irq_handlers.c`) appelle le handler puis envoie l'EOI au bon PIC, à un seul endroit. Sans cet acquittement le PIC reste bloqué et aucune autre interruption matérielle ne peut se déclencher. Pour les IRQ du PIC esclave (8 à 15, dont la souris sur l'IRQ 12), l'EOI est envoyé aux deux PIC. Les IRQ parasites 7 et 15 sont détectées en lisant le registre ISR du PIC, et ignorées.

## Ce qui est appelé ensuite

Les adresses de ces stubs sont enregistrées dans l'IDT par `isr_init` dans [`isr.c`](./isr). C'est la dernière étape avant que l'IDT soit opérationnelle.