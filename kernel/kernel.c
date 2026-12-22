#include "../kernel/drivers/mouse/mouse.h"
#include "../kernel/serial/com1.h"
#include "Graphic/core/framebuffer.h"
#include "Graphic/gfx.h"
#include "Graphic/renderer/2d_renderer.h"
#include "Graphic/renderer/ssaa.h"
#include "Graphic/ui/wallpaper/png.h"
#include "VaultFs/vault_global.h"
#include "font.h"
#include "gdt.h"
#include "idt/gdt.h"
#include "idt/idt.h"
#include "idt/isr.h"
#include "kernel_panic.h"
#include "kmalloc.h"
#include "limine_request.h"
#include "memory/paging.h"
#include "memory/pmm.h"
#include "pic/pic8089.h"
#include "pit/pit.h"
#include "proc/tss.h"
#include "rgba.h"
#include "ring_buffer.h"
#include "sdf.h"
#include "sqrt.h"
#include "tty/tty.h"
#include <stddef.h>
#include <stdint.h>

extern idt_entry_t idt[256];

extern char kernel_stack_guard[];

static void boot_fail(const char *msg) {
  serial_print("[KERNEL] FATAL: ");
  serial_print(msg);
  serial_print("\n");
  for (;;)
    __asm__ volatile("cli; hlt");
}

void kmain(void) {
  serial_init();
  gdt_init();
  idt_init();
  isr_init();

  if (!LIMINE_BASE_REVISION_SUPPORTED)
    boot_fail("Limine base revision 3 not supported by this bootloader");
  if (memmap_request.response == NULL)
    boot_fail("no memory map from Limine");
  if (hhdm_request.response == NULL)
    boot_fail("no HHDM from Limine");
  if (kernel_address_request.response == NULL)
    boot_fail("no kernel address from Limine");
  if (!fb_available())
    boot_fail("no usable 32 bpp RGB framebuffer from Limine");

  enable_nxe();
  pmm_init(memmap_request.response);
  address_space_t *kernel_space = vmm_create_kernel_space();
  if (!kernel_space)
    boot_fail("failed to create kernel space");
  pmm_init_full(memmap_request.response);
  vmm_apply_nx(kernel_space);
  vmm_unmap(kernel_space, (uint64_t)&kernel_stack_guard, 0);
  pat_init();
  Canvas screen = fb_get_canvas();
  vmm_map_framebuffer(kernel_space, &screen);
  vmm_switch_space(kernel_space);
  pmm_switch_to_full();
  enable_wp();
  pic_init();
  pit_init(1000);
  tss_init();
  vmm_set_readonly(kernel_space, (uint64_t)gdt,
                   sizeof(gdt_entry_t) * GDT_ENTRY_COUNT);
  vmm_set_readonly(kernel_space, tss_get_addr(), tss_get_size());

#if 0
        serial_print("[TEST] Tentative d'ecriture sur IDT ...\n");
        volatile uint8_t *test = (volatile uint8_t *)idt;
        *test = 0xFF;
        serial_print("[TEST] ERREUR: l'ecriture a reussi, RO ne fonctionne pas !\n");
#endif

  gfx_init(&screen);
  tty_init(screen);
  __asm__ volatile("sti");
  pic_clear_mask(0);
  pic_clear_mask(1);
  Canvas cv = fb_get_canvas();
  vaultfs_init(&g_vaultfs);
  // vmm_set_readonly(kernel_space, (uint64_t)&g_vaultfs.layer1,
  // sizeof(VaultIndex));
  mouse_init();
  shell_run(&cv);
  while (1) {
    __asm__("hlt");
  }
}
