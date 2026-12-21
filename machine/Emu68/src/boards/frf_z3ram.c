/*
 * FRF virtual Zorro III Fast RAM
 * 128 MB, normally autoconfigured at $40000000-$47ffffff.
 */
#include <stdint.h>
#include <boards.h>
#include <mmu.h>
#include <support.h>

#define FRF_Z3RAM_BYTES (128u * 1024u * 1024u)

uintptr_t frf_z3ram_phys = 0;
uint32_t frf_z3ram_guest_base;
#ifdef AGA_H6
uint32_t  frf_z3ram_size = 64u * 1024u * 1024u;     /* of 512 MB in all */
#else
uint32_t  frf_z3ram_size = FRF_Z3RAM_BYTES;
#endif

/* Standard nibble-wired Autoconfig representation.
   Logical configuration:
      A3 11 B0 00 6D 73 00 00 00 01 00 00 00 00 00 00
   A3/B0 describe a 128 MB Zorro III memory board.
 */
#define AC_NIB(n) ((uint16_t)(((n) & 0x0fu) << 12))
#define AC_DIR(b) AC_NIB((b) >> 4), AC_NIB(b)
#define AC_INV(b) AC_NIB((~(b)) >> 4), AC_NIB(~(b))

static uint16_t frf_z3rom[32] = {
    AC_DIR(0xA3),
    AC_INV(0x11),
    AC_INV(0xB0),
    AC_INV(0x00),
    AC_INV(0x6D), AC_INV(0x73),
    AC_INV(0x00), AC_INV(0x00), AC_INV(0x00), AC_INV(0x01),
    AC_INV(0x00), AC_INV(0x00), AC_INV(0x00), AC_INV(0x00),
    AC_INV(0x00), AC_INV(0x00)
};

static void frf_z3ram_map(struct ExpansionBoard *board)
{
    if (!frf_z3ram_phys || !frf_z3ram_size) {
        kprintf("[BOARD] FRF ZIII RAM has no backing memory; ignored\\n");
        return;
    }

    kprintf("[BOARD] Mapping FRF ZIII Fast RAM at %08x-%08x (%u MiB), phys %p\\n",
            board->map_base,
            board->map_base + frf_z3ram_size - 1,
            frf_z3ram_size >> 20,
            frf_z3ram_phys);

    mmu_map(frf_z3ram_phys, board->map_base, frf_z3ram_size,
            MMU_ACCESS | MMU_ISHARE | MMU_ALLOW_EL0 | MMU_ATTR_CACHED, 0);
    __asm__ volatile("dsb ish; isb" ::: "memory");
    frf_z3ram_guest_base=board->map_base;
}

static struct ExpansionBoard frf_z3_board = {
    frf_z3rom,
    FRF_Z3RAM_BYTES,
    0,
    1,
    1,
    frf_z3ram_map
};

static void * __attribute__((used, section(".boards.z3"))) frf_z3_board_ref = &frf_z3_board;

/* BM-Amiga: size from the .uae (z3mem_size). The backing memory was carved
   for 128 MB in mmu_init(); a smaller board just uses the start of it.
   Zorro III extended size codes: 0 = 16 MB ... 3 = 128 MB, 4 = 256 MB, 5 = 512 MB. */
void frf_z3ram_configure(uint32_t mb)
{
    int code;
#ifdef AGA_H6       /* no more than mmu_init() found room for; the .uae asks for 128 MB */
    if (mb > (frf_z3ram_size >> 20)) mb = frf_z3ram_size >> 20;
#endif
    switch (mb) {
    case 16:  code = 0; break;
    case 32:  code = 1; break;
    case 64:  code = 2; break;
    case 128: code = 3; break;
    case 256: code = 4; break;
    case 512: code = 5; break;
    default:  code = -1; break;
    }
    if (code < 0) {
        frf_z3_board.enabled = 0;
        kprintf("[BOARD] FRF ZIII Fast RAM: off\n");
        return;
    }
    frf_z3_board.enabled = 1;
    frf_z3_board.rom_size = mb << 20;
    if (frf_z3ram_size > (mb << 20)) frf_z3ram_size = mb << 20;
    frf_z3rom[1] = AC_NIB(code);
    kprintf("[BOARD] FRF ZIII Fast RAM: %u MB\n", mb);
}
