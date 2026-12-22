---
sidebar_position: 3
title: Entry
---

# Entry

## Rôle
Point d'entrée du kernel : active SSE, met en place la stack kernel, puis transfère l'exécution vers le code C.

## Fichier source
- `entry.asm`

## Fonctionnement

### SSE
SSE est activé au démarrage : dans `cr0`, l'émulation FPU est coupée (bit `EM`) et le bit `MP` est mis à 1. Dans `cr4`, les bits 9 (`OSFXSR`, autorise `FXSAVE`/`FXRSTOR` et SSE) et 10 (`OSXMMEXCPT`, active les exceptions `#XF`) sont mis à 1.

### Segments
Seuls `fs` et `gs` sont mis à zéro, ils ne sont pas utilisés en 64 bits. `ss`, `ds` et `es` ne sont pas touchés ici : dans le GDT de Limine, `0x10` est un segment 16 bits, les recharger avec cette valeur serait faux. Ils sont rechargés avec `0x10` par `gdt_init`, une fois le GDT du kernel en place.

### Stack kernel
Une stack de **64 Ko** est réservée statiquement en `.bss`, précédée d'une page de garde de 4 Ko :

```nasm
section .bss nobits alloc noexec write align=4096

kernel_stack_guard:
  resb 4096

kernel_stack_bottom:
  resb 65536

kernel_stack_top:
```

La page de garde est démappée par `kmain` : si la stack déborde, le CPU déclenche un page fault au lieu d'écraser silencieusement la mémoire juste en dessous.

`rsp` est pointé sur `kernel_stack_top`, la stack x86 croît vers le bas, donc on part du sommet. Elle est ensuite alignée sur **16 octets** :

```nasm
and rsp, ~0xF
```

Cet alignement est imposé par l'ABI System V x86-64 : toute instruction `call` attend une stack alignée sur 16 octets au moment de l'appel. Le non-respect de cette contrainte provoque des comportements indéfinis sur les instructions SSE.

### Appel de kmain
`rbp` est mis à zéro avant l'appel :

```nasm
xor rbp, rbp
```

Cela marque le bas de la call stack, les outils de debug (stack unwinder) s'arrêtent quand ils rencontrent `rbp = 0`. Puis `kmain` est appelé :

```nasm
call kmain
```

### Boucle de halt
Si `kmain` retourne (ce qui ne devrait jamais arriver), le CPU est gelé proprement :

```nasm
cli
.halt:
    hlt
    jmp .halt
```

`cli` coupe les interruptions pour éviter toute reprise d'exécution. `hlt` suspend le CPU jusqu'à la prochaine interruption, comme elles sont désactivées, le CPU reste suspendu indéfiniment. Le `jmp .halt` est une sécurité au cas où une interruption non masquable (NMI) réveille le CPU malgré tout.

## Ce qui est appelé ensuite
Une fois la stack en place, `entry.asm` saute dans [`kmain`](../kernel/kmain)
