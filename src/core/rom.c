#include "rom.h"

static uint32_t be32(const uint8_t *p)
{
    return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3];
}

/* Sum of all longwords with end-around carry; a valid ROM gives $FFFFFFFF. */
uint32_t rom_checksum(const uint8_t *data, size_t size)
{
    uint32_t sum = 0;
    for (size_t i = 0; i + 3 < size; i += 4) {
        uint32_t v = be32(data + i);
        uint32_t prev = sum;
        sum += v;
        if (sum < prev) sum++;
    }
    return sum;
}

static const char *rom_name(uint16_t ver, uint16_t rev)
{
    switch (ver) {
    case 39: return "Kickstart 3.0";
    case 40: return rev == 68 ? "Kickstart 3.1 (40.68)" : "Kickstart 3.1";
    case 45: return "Kickstart 3.9 (patched)";
    case 46: return "Kickstart 3.1.4";
    case 47: return "Kickstart 3.2";
    default: return ver < 39 ? "pre-AGA Kickstart (not A1200)" : "unknown Kickstart";
    }
}

rom_status_t rom_check(const uint8_t *data, size_t size, rom_info_t *info)
{
    static const char magic[] = "AMIROMTYPE1";
    int encrypted = size >= 11;
    for (int i = 0; encrypted && i < 11; i++)
        if (data[i] != (uint8_t)magic[i]) encrypted = 0;
    if (encrypted) return ROM_ENCRYPTED;

    if (size != 256u * 1024u && size != 512u * 1024u) return ROM_BAD_SIZE;
    if (rom_checksum(data, size) != 0xFFFFFFFFu) return ROM_BAD_CHECKSUM;

    if (info) {
        info->size        = (uint32_t)size;
        info->initial_ssp = be32(data);
        info->initial_pc  = be32(data + 4);
        info->version     = (uint16_t)(data[12] << 8 | data[13]);
        info->revision    = (uint16_t)(data[14] << 8 | data[15]);
        info->name        = rom_name(info->version, info->revision);
        static const char aros[] = "AROS";              /* AROS marks its ROMs at $18 */
        int is_aros = 1;
        for (int i = 0; i < 4; i++) if (data[0x18 + i] != (uint8_t)aros[i]) is_aros = 0;
        if (is_aros) info->name = data[0x1D] == 'E' ? "AROS extended ROM" : "AROS ROM";
    }
    return ROM_OK;
}

const char *rom_status_str(rom_status_t s)
{
    switch (s) {
    case ROM_OK:           return "ok";
    case ROM_BAD_SIZE:     return "not 256 KB or 512 KB";
    case ROM_BAD_CHECKSUM: return "checksum mismatch (corrupt or byte-swapped?)";
    case ROM_ENCRYPTED:    return "encrypted Cloanto ROM (decrypt it with rom.key first)";
    }
    return "?";
}
