<p align="center">
  <pre align="center">
888     888                  888 888          .d88888b.   .d8888b. 
888     888                  888 888         d88P"Y88b d88P  Y88b 
Y88b   d88P 8888b.  888  888 888 888888      888     888  "Y888b. 
 Y88b d88P     "88b 888  888 888 888         888     888     "Y88b.
  Y88o88P  .d888888 888  888 888 888  888888 888     888       "888
   Y888P   888  888 Y88b 888 888 Y88b.       Y88b. .d88P Y88b  d88P
    Y8P    "Y888888  "Y88888 888  "Y888       "Y88888P"   "Y8888P" 
  </pre>
</p>

<p align="center">
  <strong>Système d'exploitation 64 bits écrit from scratch — Tout casser sans jamais briser.</strong>
</p>

<p align="center">
  <img src="https://img.shields.io/badge/Gentoo-54487A?style=flat&logo=gentoo&logoColor=white" />
  <img src="https://img.shields.io/badge/language-C%20%7C%20ASM-lightgrey" />
  <img src="https://img.shields.io/badge/bootloader-Limine-orange" />
  <img src="https://img.shields.io/badge/license-MIT-green" />
</p>

---

## Table des matières

- [Concept](#concept)
- [Screenshots](#screenshots)
- [Architecture](#architecture)
- [VaultFs](#vaultfs)
- [Commandes](#commandes)
- [Prérequis](#prérequis)
- [Build & Run](#build--run)
- [Structure du projet](#structure-du-projet)
- [État actuel](#état-actuel)
- [Ce qui est prévu](#ce-qui-est-prévu)
- [Ressources](#ressources)

---

## Screenshots

### Aujourd'hui
| VaultOs Shell & VaultFs | VaultOs Shell & VaultFs |
|:------------------------:|:------------------------:|
| ![Shell](Images/shell1.png) | ![Shell](Images/shell2.png) |
| *Shell interactif avec navigation VaultFs* | *Shell interactif avec navigation VaultFs* |

| Kernel Panic |
|:------------:|
| ![Kernel Panic](Images/kernelpanic.png) |
| *Kernel panic handler* |

### Avant
| Shell (early) | Kernel Panic (early) |
|:-------------:|:--------------------:|
| ![Shell](Images/shell.png) | ![Kernel Panic](Images/kernel_panic.png) |
| *Premières versions du shell* | *Kernel panic handler* |

> ⚠️ Les screenshots sont pris sous QEMU et peuvent paraître moins nets qu'en conditions réelles — VaultOs tourne sur vrai hardware et le rendu y est nettement plus propre et plus fluide.

## Concept

VaultOs est un système d'exploitation 64 bits construit de zéro, sans libc externe, sans framework.

Son principe central : **un noyau immuable que rien ne peut corrompre, entouré d'environnements utilisateur que l'on peut casser librement.**

Peu importe ce qui se passe dans l'espace utilisateur — mauvaise config, driver planté, environnement graphique cassé — le Core reste intact et le système reste toujours récupérable.

> **Expérimente sans jamais casser ton OS.**

---

## Architecture

VaultOs adopte une architecture inspirée des noyaux monolithiques (Windows NT), avec à terme une séparation stricte entre le Core immuable et les espaces utilisateur isolés par profil. Pour l'instant tout tourne en ring 0 : le mode utilisateur, les syscalls et le context switch sont prévus.

### Mémoire

| Composant | Rôle |
|-----------|------|
| **PMM** | Allocateur physique bitmap, bootstrap |
| **VMM** | Gestion de la mémoire virtuelle, pagination 64 bits |
| **Heap** | `kmalloc` à classes de tailles (32 o à 2 Ko) + grandes allocations en pages |

### Interruptions & CPU

| Composant | Rôle |
|-----------|------|
| **GDT** | Segments noyau / utilisateur |
| **IDT** | 256 entrées, 48 remplies (32 exceptions + 16 IRQ), #DF/NMI/#MC sur piles IST |
| **TSS** | RSP0 et piles IST (mise à jour au context switch : prévu) |
| **PIC** | Remappé, stub IRQ générique, IRQ parasites 7/15 ignorées |

### Graphique

- Framebuffer via Limine
- Primitives de dessin (`put_pixel`, `draw_rectangle`, `draw_circle`, `color_screen`)
- **SSAA** et **SDF** fonctionnels
- Décodeur PNG (DEFLATE, 8 bits, RGB/RGBA/gris) *(en cours)*

### Shell & TTY

- TTY fonctionnel avec couleurs
- Shell interactif intégré au noyau

---

## VaultFs

VaultFs est le système de fichiers conçu spécifiquement pour VaultOs. Aucun filesystem existant ne proposant d'isolation native par profil, il a été inventé de 0 pour incarner le principe central de l'OS.

### Modèle 3 couches

```
Layer 0 (Core)     ←  Lecture seule, partagé entre tous les profils
Layer 1 (Shared)   ←  Fichiers publiés par les profils, visibles de tous
Layer 2 (Private)  ←  Espace privé par profil, modifiable librement
```

La résolution d'un chemin cherche d'abord dans le Layer 2 du profil courant, puis Layer 1, puis Layer 0. Un nœud marqué `VAULT_DELETED` dans le Layer 2 masque les couches inférieures (copy-on-write : le fichier d'origine n'est jamais touché).

Chaque profil possède son propre espace de fichiers. Pour rendre un fichier visible aux autres profils, il faut explicitement le **publier** vers la couche partagée. Si un autre profil modifie ce fichier, une copie privée est créée automatiquement, le fichier source reste intact. Seul le profil qui a créé un fichier peut le supprimer.

Concrètement : deux profils peuvent avoir des dotfiles complètement différents pour le même programme. C'est la différence fondamentale avec Linux.

### Sécurité by design

VaultFs offre une résistance structurelle aux logiciels malveillants :

- **Un virus infiltré dans un profil** ne trouve que des fichiers temporaires et volatiles, les données importantes sont dans la couche partagée, hors de sa portée directe, autrement dit hors de sa vue.

### Faille

Comme tout système d'exploitation, VaultOs n'est pas exempt de failles kernel. L'élévation de privilèges ou une corruption mémoire restent des vecteurs d'attaque théoriquesm, le modèle de sécurité de VaultFs réduit énormément la surface d'exposition, mais ne remplace pas la robustesse du noyau lui-même. Cepandant, je vous souhaite bon courage pour trouver une faille dans un noyau.

---

## Commandes

| Commande | Description |
|----------|-------------|
| `help` | Affiche la liste des commandes disponibles |
| `clear` | Efface le terminal |
| `reboot` | Redémarre le système |
| `kernelpanic` | Déclenche un kernel panic (test) |
| `say <texte>` | Affiche un message |
| `ls` | Liste les fichiers et dossiers du répertoire courant |
| `cat <fichier>` | Affiche le contenu d'un fichier |
| `write <nom> <contenu>` | Crée ou écrase un fichier avec le contenu donné |
| `mkdir <dossier>` | Crée un répertoire |
| `rm <chemin>` | Supprime un fichier ou un dossier vide (masque un fichier partagé ou Core pour ce profil) |
| `cd <chemin>` | Change de répertoire (`..` et `.` gérés) |
| `publish <fichier>` | Publie un fichier vers la couche partagée (Layer 1) |
| `depublish <fichier>` | Ramène un fichier publié dans la couche privée |
| `list profile` | Liste tous les profils existants |
| `create profile <nom>` | Crée un nouveau profil |
| `switch profile <nom>` | Bascule vers un autre profil |
| `destroy profile <nom>` | Supprime un profil et ses fichiers |
| `keymap <azerty\|qwerty>` | Change la disposition du clavier |

---

## Prérequis

| Outil | Version minimale | Rôle |
|-------|-----------------|------|
| `x86_64-elf-gcc` | ≥ 12 | Cross-compilateur C 64 bits |
| `nasm` | ≥ 2.15 | Assembleur |
| `x86_64-elf-ld` | — | Linker |
| `qemu-system-x86_64` | ≥ 7 | Émulateur |
| `limine` | v7+ | Bootloader |

---

## Build & Run

```bash
# Cloner le dépôt
git clone https://github.com/nathanWorkout/Nathan-OS
cd Nathan-OS

# Compiler et lancer QEMU directement
make full

# Créer uniquement l'image BIOS + UEFI (sans lancer QEMU)
make img

# Écrire l'image sur une clé USB (le périphérique est obligatoire)
make usb DEV=/dev/sdX
```

---

## Structure du projet

```
Nathan-OS/
├── boot/                        # Bootloader Limine
├── kernel/
│   ├── drivers/
│   │   ├── keyboard/            # Driver clavier PS/2
│   │   └── mouse/               # Driver souris PS/2
│   ├── Graphic/
│   │   ├── core/                # Framebuffer, police, couleurs
│   │   ├── renderer/            # Rendu 2D, SDF, SSAA
│   │   └── ui/                  # Kernel panic, profil par défaut, PNG
│   ├── idt/                     # Interruptions & exceptions
│   ├── io/                      # Ports E/S
│   ├── lib/                     # Libc interne (sqrt, string, memory)
│   ├── memory/                  # PMM, VMM, heap
│   ├── pic/                     # PIC
│   ├── pit/                     # Timer
│   ├── proc/                    # Processus & scheduler (en cours)
│   ├── serial/                  # Port série COM1
│   ├── shell/                   # Shell intégré
│   ├── tty/                     # Terminal virtuel
│   └── VaultFs/                 # Système de fichiers VaultFs
├── Images/                      # Captures d'écran
├── build/                       # Objets compilés (généré)
├── limine.conf
├── linker.ld
└── Makefile

### Ce qui est prévu

**Interface graphique, 3 modes**

- **Mode Windows-like** : un bureau clé en main avec beaucoup d'options de personnalisation, pour ceux qui veulent quelque chose de fonctionnel sans configuration.
- **Mode tiling** : inspiré de Hyprland, Niri ou i3. Tu pars d'une interface vide et tu construis ton environnement via des scripts — la philosophie des WM Linux. Des presets seront proposés.
- **Mode canvas infini** : inspiré de vxwm et Drift WM, un espace de travail 2D libre pour les esprits créatifs. Configurable via dotfiles, avec des presets disponibles.

**Compatibilité logicielle**

Un script de conversion `.deb` → `.napp` (Nathan Application) sera fourni. Presque toutes les applications Linux proposent un `.deb`, ce qui ouvre une compatibilité logicielle très large dès le départ.

**Sécurité**

Un antivirus intégré au kernel, surveillant le taux d'écriture dans la couche partagée de VaultFs pour détecter tout comportement anormal.
