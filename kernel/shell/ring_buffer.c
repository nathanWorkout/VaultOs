#include <stdint.h>
#include "ring_buffer.h"
#include "../tty/tty.h"
#include "string.h"
#include "../Graphic/core/rgba.h"
#include "com1.h"
#include "../Graphic/ui/kernel_panic.h"
#include "VaultFs/vaultfs.h"
#include "VaultFs/vault_global.h"
#include "../Graphic/ui/default_profile.h"
#include "../Graphic/ui/wallpaper/png.h"
#include "../memory/kmalloc.h"
#include "../drivers/keyboard/keyboard.h"
#include <stddef.h>

#define VERSION "0.1"
#define BUILD_DATE __DATE__
#define BUILD_TIME __TIME__
#define COL_ASCII    rgba( 10, 132, 255, 255)
#define COL_PROMPT   rgba( 10, 132, 255, 255)
#define COL_PROMPT2  rgba( 99,  99, 102, 255)
#define COL_INPUT    rgba(229, 229, 234, 255)
#define COL_OUTPUT   rgba(142, 142, 147, 255)
#define COL_SAY      rgba(255, 214,  10, 255)
#define COL_ERROR    rgba(255,  69,  58, 255)

static uint64_t current_profile_id = 1;

extern volatile uint64_t pit_ticks;
static ring_buffer_t rb; // Ring buffer for keyboard input

extern const uint8_t _binary_kernel_Graphic_ui_wallpaper_wallpaper_png_start[];
extern const uint8_t _binary_kernel_Graphic_ui_wallpaper_wallpaper_png_end[];


// Push a character into the input ring buffer, called from IRQ1 handler
void input_push(char c) {
    uint16_t head = rb.head;
    uint16_t next = (head + 1) % RING_BUFFER_SIZE;
    if (next == rb.tail)
        return;
    rb.buffer[head] = c;
    __atomic_store_n(&rb.head, next, __ATOMIC_RELEASE);
}

char input_pop(void) {
    uint16_t tail = rb.tail;
    if (tail == __atomic_load_n(&rb.head, __ATOMIC_ACQUIRE))
        return 0;
    char c = rb.buffer[tail];
    __atomic_store_n(&rb.tail, (uint16_t)((tail + 1) % RING_BUFFER_SIZE), __ATOMIC_RELEASE);
    return c;
}

int input_has_data(void) {
    return rb.tail != __atomic_load_n(&rb.head, __ATOMIC_ACQUIRE);
}

// Block until a key is pressed, blink cursor every 500ms while waiting
char get_key(void) {
    uint64_t last = pit_ticks;
    int visible = 1;
    tty_draw_cursor(1);
    while (!input_has_data()) {
        if (pit_ticks - last >= 500) {
            visible ^= 1;
            tty_draw_cursor(visible);
            last = pit_ticks;
        }
        __asm__ volatile("cli" ::: "memory");
        if (input_has_data())
            __asm__ volatile("sti" ::: "memory");
        else
            __asm__ volatile("sti; hlt" ::: "memory");
    }
    tty_draw_cursor(0);
    return input_pop();
}

// Read a line from keyboard input into buffer, handle backspace
void readline(char *buffer, int max) {
    int i = 0;
    while (i < max - 1) {
        char c = get_key();
        if (c == '\n') {
            putchar('\n');
            break;
        } else if (c == '\b') {
            if (i > 0) {
                i--;
                buffer[i] = 0;
                putchar('\b');
            }
        } else if ((unsigned char)c >= 0x20 && (unsigned char)c < 0x7F) {
            putchar(c);
            buffer[i] = c;
            i++;
        }
    }
    while (i > 0 && buffer[i - 1] == ' ') i--;
    buffer[i] = '\0';
    int start = 0;
    while (buffer[start] == ' ') start++;
    if (start > 0) {
        int j = 0;
        while (buffer[start + j] != '\0') {
            buffer[j] = buffer[start + j];
            j++;
        }
        buffer[j] = '\0';
    }
}

// ==================== Rice =======================

int strlen(const char *s);

void print_centered(const char *str) {
    int pad = (tty_get_cols() - strlen(str)) / 2;
    for (int i = 0; i < pad; i++) putchar(' ');
    puts(str);
}

void print_motd(void) {
    putchar('\n');
    putchar('\n');
    putchar('\n');
    tty_set_color(COL_ASCII);
    print_centered("888     888                  888 888          .d88888b.   .d8888b.");
    print_centered("888     888                  888 888         d88P\"Y88b d88P  Y88b");
    print_centered("Y88b   d88P 8888b.  888  888 888 888888      888     888  \"Y888b.");
    print_centered("Y88b d88P     \"88b 888  888 888 888         888     888     \"Y88b.");
    print_centered("  Y88o88P  .d888888 888  888 888 888  888888 888     888       \"888");
    print_centered("   Y888P   888  888 Y88b 888 888 Y88b.       Y88b. .d88P Y88b  d88P");
    print_centered("    Y8P    \"Y888888  \"Y88888 888  \"Y888       \"Y88888P\"   \"Y8888P\"");
    putchar('\n');
    tty_set_color(COL_OUTPUT);
    print_centered("Version " VERSION " - " BUILD_DATE " - " BUILD_TIME);
    putchar('\n');
    tty_set_color(COL_PROMPT2);
    print_centered("--------------------------------------------------------------------------------");
    putchar('\n');
    tty_set_color(COL_INPUT);
    print_centered("Type 'help' for available commands.");
    putchar('\n');
}

static void ls_print(VaultNode *node, void *ctx) {
    (void)ctx;
    if (node->type == VAULT_DIR)
        printk("%s/\n", node->name);
    else
        puts(node->name);
}

// Main shell loop
void shell_run(Canvas *cv) {

    vaultfs_create_profile(&g_vaultfs, 1, "default");
    uint64_t next_profile_id = 2;

    uint64_t png_size = _binary_kernel_Graphic_ui_wallpaper_wallpaper_png_end
        - _binary_kernel_Graphic_ui_wallpaper_wallpaper_png_start;

    vaultfs_write(&g_vaultfs, 1, "wallpaper.png",
        _binary_kernel_Graphic_ui_wallpaper_wallpaper_png_start,
        png_size);

    char buf[256];

    print_motd();
    while (1) {

        tty_set_color(COL_PROMPT);
        printk("vault-os");
        tty_set_color(COL_PROMPT2);
        char cwd_display[256];
        vaultfs_get_cwd_path(&g_vaultfs, current_profile_id, cwd_display, 256);
        printk(" %s ", cwd_display);
        tty_set_color(COL_PROMPT);
        printk("%% ");
        tty_set_color(COL_INPUT);
        readline(buf, 256);

        if (strcmp(buf, "help") == 0) {
            tty_set_color(COL_OUTPUT);
            puts("  clear                      clear the screen");
            puts("  keymap <azerty|qwerty>     change the keyboard layout");
            puts("  say <text>                 print text to screen");
            puts("  reboot                     reboot the system");
            puts("  kernelpanic                trigger a kernel panic");
            puts("  ls                         list files in current directory");
            puts("  cat <file>                 print file content");
            puts("  write <file> <content>     write content to file");
            puts("  rm <path>                  delete a file or an empty directory");
            puts("  mkdir <dir>                create a directory");
            puts("  cd <path>                  change directory");
            puts("  publish <file>             publish file to shared layer");
            puts("  depublish <file>           move file back to private layer");
            puts("  list profile               list all profiles");
            puts("  create profile <name>      create a new profile");
            puts("  switch profile <name>      switch to another profile");
            puts("  destroy profile <name>     destroy a profile and its files");
            tty_set_color(COL_INPUT);
        }

        else if (strcmp(buf, "clear") == 0)
            tty_clear();

        else if (strcmp(buf, "keymap azerty") == 0)
            keyboard_set_layout(1);

        else if (strcmp(buf, "keymap qwerty") == 0)
            keyboard_set_layout(0);

        else if (strcmp(buf, "reboot") == 0)
            tty_reboot();

        else if (strncmp(buf, "say ", 4) == 0) {
            tty_set_color(COL_SAY);
            puts(buf + 4);
            tty_set_color(COL_INPUT);
        }

        else if (strcmp(buf, "kernelpanic") == 0)
            kernel_panic_msg("Manual kernel panic from the shell");

        else if (strcmp(buf, "testgui") == 0) {
            uint64_t size;
            const uint8_t *raw = vaultfs_read(&g_vaultfs, current_profile_id, "/wallpaper.png", &size);
            if (raw == NULL) {
                tty_set_color(COL_ERROR);
                puts("error: wallpaper.png not found in filesystem");
            } else {
                PngContext ctx = png_decode(raw, (uint32_t)size);
                serial_println("color_type : ");
                serial_print_hex(ctx.color_type);
                serial_println("\n");
                serial_println("width : ");
                serial_print_hex(ctx.width);
                serial_println("\n");
                serial_println("height : ");
                serial_print_hex(ctx.height);
                serial_println("\n");
                default_profile_init(*cv, ctx);
                if (ctx.pixels) kfree(ctx.pixels);
                get_key();
                tty_clear();
            }
            tty_set_color(COL_INPUT);
        }

        /*
         * Ls walks all 3 layers from top to bottom (layer2 -> layer1 -> layer0).
         * A file in a higher layer hides files with the same name in lower layers.
         * layer2 = profile private, layer1 = shared, layer0 = system (read-only)
         * */
        else if (strcmp(buf, "ls") == 0) {
            tty_set_color(COL_OUTPUT);

            if (vaultfs_list(&g_vaultfs, current_profile_id, ls_print, NULL) != 0) {
                tty_set_color(COL_ERROR);
                puts("error: no active profile found");
            }
            tty_set_color(COL_INPUT);
        }

        else if (strncmp(buf, "write ", 6) == 0) {
            char *args = buf + 6;
            char *space = args;
            while (*space && *space != ' ') space++;
            if (*space == '\0') {
                tty_set_color(COL_ERROR);
                puts("usage: write <name> <content>");
                puts("error: missing argument, expected filename and content");
            } else {
                *space = '\0';
                char *name = args;
                char *content = space + 1;
                int ret = vaultfs_write(&g_vaultfs, current_profile_id, name, (uint8_t *)content, strlen(content) + 1);
                if (ret != 0) {
                    tty_set_color(COL_ERROR);
                    puts("error: cannot write file (read-only or out of memory)");
                }
            }
            tty_set_color(COL_INPUT);
        }

        else if (strncmp(buf, "cat ", 4) == 0) {
            char *path = buf + 4;
            uint64_t size = 0;
            const uint8_t *data = vaultfs_read(&g_vaultfs, current_profile_id, path, &size);
            if (data == NULL) {
                tty_set_color(COL_ERROR);
                printk("error: '%s' not found\n", path);
            } else {
                tty_set_color(COL_OUTPUT);
                for (uint64_t i = 0; i < size; i++) {
                    if (data[i] != '\0') putchar(data[i]);
                }
                putchar('\n');
            }
            tty_set_color(COL_INPUT);
        }

        else if (strncmp(buf, "cd ", 3) == 0) {
            char *path = buf + 3;
            int ret = vaultfs_cd(&g_vaultfs, current_profile_id, path);
            if (ret != 0) {
                tty_set_color(COL_ERROR);
                printk("error: directory '%s' not found\n", path);
            }
            tty_set_color(COL_INPUT);
        }

        else if (strncmp(buf, "rm ", 3) == 0) {
            char *path = buf + 3;
            int ret = vaultfs_delete(&g_vaultfs, current_profile_id, path);
            if (ret != 0) {
                tty_set_color(COL_ERROR);
                printk("error: cannot delete '%s' (not found, directory not empty or in use)\n", path);
            }
            tty_set_color(COL_INPUT);
        }

        else if (strncmp(buf, "mkdir ", 6) == 0) {
            char *path = buf + 6;
            int ret = vaultfs_mkdir(&g_vaultfs, current_profile_id, path);
            if (ret != 0) {
                tty_set_color(COL_ERROR);
                printk("error: cannot create directory '%s' (already exists or out of memory)\n", path);
            }
            tty_set_color(COL_INPUT);
        }

        else if (strncmp(buf, "publish ", 8) == 0) {
            char *path = buf + 8;
            int ret = vaultfs_publish(&g_vaultfs, current_profile_id, path);
            if (ret != 0) {
                tty_set_color(COL_ERROR);
                printk("error: cannot publish '%s' (not in private layer or already published)\n", path);
            }
            tty_set_color(COL_INPUT);
        }

        else if (strncmp(buf, "depublish ", 10) == 0) {
            char *path = buf + 10;
            int ret = vaultfs_depublish(&g_vaultfs, current_profile_id, path);
            if (ret != 0) {
                tty_set_color(COL_ERROR);
                printk("error: cannot depublish '%s' (not found in shared layer or not owner)\n", path);
            }
            tty_set_color(COL_INPUT);
        }

        else if (strcmp(buf, "list profile") == 0) {
            tty_set_color(COL_OUTPUT);
            if (g_vaultfs.profile_count == 0) {
                tty_set_color(COL_ERROR);
                puts("error: no profiles exist");
            } else {
                for (uint8_t i = 0; i < g_vaultfs.profile_count; i++) {
                    if (g_vaultfs.profiles[i].profile_id == current_profile_id)
                        printk("> %s (active)\n", g_vaultfs.profiles[i].name);
                    else
                        printk("  %s\n", g_vaultfs.profiles[i].name);
                }
            }
            tty_set_color(COL_INPUT);
        }

        else if (strncmp(buf, "create profile ", 15) == 0) {
            char *name = buf + 15;
            if (name[0] == '\0') {
                tty_set_color(COL_ERROR);
                puts("usage: create profile <name>");
                puts("error: missing profile name");
            } else {
                int ret = vaultfs_create_profile(&g_vaultfs, next_profile_id, name);
                if (ret != 0) {
                    tty_set_color(COL_ERROR);
                    puts("error: cannot create profile (name already used or limit of 16 profiles reached)");
                } else {
                    next_profile_id++;
                    tty_set_color(COL_OUTPUT);
                    printk("profile '%s' created\n", name);
                }
            }
            tty_set_color(COL_INPUT);
        }

        else if (strncmp(buf, "switch profile ", 15) == 0) {
            char *name = buf + 15;
            VaultProfile *p = vaultfs_find_profile_by_name(&g_vaultfs, name);
            if (p == NULL) {
                tty_set_color(COL_ERROR);
                printk("error: profile '%s' not found\n", name);
            } else {
                current_profile_id = p->profile_id;
                tty_set_color(COL_OUTPUT);
                printk("switched to profile '%s'\n", p->name);
            }
            tty_set_color(COL_INPUT);
        }

        else if (strncmp(buf, "destroy profile ", 16) == 0) {
            char *name = buf + 16;
            if (name[0] == '\0') {
                tty_set_color(COL_ERROR);
                puts("usage: destroy profile <name>");
                puts("error: missing profile name");
            } else {
                VaultProfile *p = vaultfs_find_profile_by_name(&g_vaultfs, name);
                if (p == NULL) {
                    tty_set_color(COL_ERROR);
                    printk("error: profile '%s' not found\n", name);
                } else if (p->profile_id == current_profile_id) {
                    tty_set_color(COL_ERROR);
                    puts("error: cannot destroy the currently active profile");
                } else {
                    int ret = vault_destroy_profile(&g_vaultfs, p->profile_id);
                    if (ret != 0) {
                        tty_set_color(COL_ERROR);
                        puts("error: failed to destroy profile");
                    } else {
                        tty_set_color(COL_OUTPUT);
                        printk("profile '%s' destroyed\n", name);
                    }
                }
            }
            tty_set_color(COL_INPUT);
        }

        else if (strcmp(buf, "") != 0) {
            tty_set_color(COL_ERROR);
            printk("unknown command: '%s' : type 'help' for available commands\n", buf);
            tty_set_color(COL_INPUT);
        }
    }
}
