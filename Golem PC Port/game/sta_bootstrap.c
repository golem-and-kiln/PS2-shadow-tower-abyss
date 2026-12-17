/* Shadow Tower Abyss -- Native 64-bit PC Port Bootstrap & PS2 GS Runtime Loop (`abyss.exe`).
 *
 * Bridges main_host.c, ee_ram/ee_address, disc (\TARGET\STAZ.STZ), libgraph DMA/GIF/GS,
 * paraLLEl-GS oracle / Granite Vulkan PC renderer, and Dear ImGui F1 overlay while
 * sta-decomp TUs are progressively decompiled and linked via decomp/ + patches/.
 */
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "libgraph.h"
#include "port/debug.h"
#include "port/host.h"
#include "port/overlay.h"
#include "port/platform.h"

static sceGsDBuff sta_dbuff __attribute__((aligned(16)));
static unsigned int sta_frame;

static uint32_t le32(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static int verify_sta_disc(void) {
    uint32_t lsn = 0, size = 0;
    uint8_t sec[DISC_SECTOR_SIZE];
    uint8_t elf_hdr[64];
    uint32_t magic_staz = 0, total_sz = 0, entry_count = 0, sector_bytes = 0;

    if (!port_disc_find("\\SYSTEM.CNF", &lsn, &size) || !port_disc_read(lsn, 1, sec)) {
        fprintf(stderr, "[self-test] FAIL: cannot read \\SYSTEM.CNF\n");
        return 1;
    }
    fprintf(stderr, "[self-test] SYSTEM.CNF lsn=%u size=%u\n", lsn, size);

    if (!port_disc_find("\\SLPS_252.17", &lsn, &size) || !port_disc_read(lsn, 1, sec)) {
        fprintf(stderr, "[self-test] FAIL: cannot read \\SLPS_252.17\n");
        return 1;
    }
    memcpy(elf_hdr, sec, sizeof(elf_hdr));
    if (elf_hdr[0] != 0x7F || elf_hdr[1] != 'E' || elf_hdr[2] != 'L' || elf_hdr[3] != 'F') {
        fprintf(stderr, "[self-test] FAIL: \\SLPS_252.17 is not an ELF\n");
        return 1;
    }
    fprintf(stderr, "[self-test] SLPS_252.17 lsn=%u size=%u entry=0x%08X\n", lsn, size, le32(elf_hdr + 24));

    if (!port_disc_find("\\IOPRP250.IMG", &lsn, &size) || !port_disc_read(lsn, 1, sec)) {
        fprintf(stderr, "[self-test] FAIL: cannot read \\IOPRP250.IMG\n");
        return 1;
    }
    fprintf(stderr, "[self-test] IOPRP250.IMG lsn=%u size=%u\n", lsn, size);

    if (!port_disc_find("\\TARGET\\STAZ.STZ", &lsn, &size) || !port_disc_read(lsn, 1, sec)) {
        fprintf(stderr, "[self-test] FAIL: cannot read \\TARGET\\STAZ.STZ\n");
        return 1;
    }
    magic_staz = le32(sec);
    total_sz = le32(sec + 4);
    entry_count = le32(sec + 8);
    sector_bytes = le32(sec + 12);
    if (memcmp(sec, "STAZ", 4) != 0 || entry_count != 2290u || sector_bytes != DISC_SECTOR_SIZE) {
        fprintf(stderr, "[self-test] FAIL: unexpected STAZ.STZ header (magic=0x%08X count=%u blk=%u)\n",
                magic_staz, entry_count, sector_bytes);
        return 1;
    }
    fprintf(stderr, "[self-test] STAZ.STZ lsn=%u size=%u total=0x%X entries=%u block=%u OK\n",
            lsn, size, total_sz, entry_count, sector_bytes);
    return 0;
}

static void update_clear_colour(unsigned int frame) {
    unsigned char pulse = (unsigned char)((frame / 2u) & 7u);
    unsigned char r = (unsigned char)(18u + pulse);
    unsigned char g = (unsigned char)(22u + pulse);
    unsigned char b = (unsigned char)(36u + pulse * 2u);

    sceGsSetDefClear(&sta_dbuff.clear0, 3, 0x800 - (640 >> 1), 0x800 - (448 >> 1), 640, 448, r, g, b, 0x80, 0);
    sceGsSetDefClear(&sta_dbuff.clear1, 3, 0x800 - (640 >> 1), 0x800 - (448 >> 1), 640, 448, r, g, b, 0x80, 0);
}

int sta_game_main(void) {
    int rc = verify_sta_disc();

    if (rc != 0) {
        return rc;
    }
    if (port_options.self_test) {
        fprintf(stderr, "[self-test] ee_ram=%p scratchpad=%p PASS\n", (void *)ee_ram, (void *)ee_scratchpad);
        return 0;
    }

    /* Boot the double-buffered 640x448 PS2 GS loop (matching holyland core/system.c init). */
    sceGsSyncV(0);
    sceGsSyncV(0);
    sceGsResetGraph(0, 1, 2, 0);
    sceGsSetDefDBuff(&sta_dbuff, 0, 640, 448, 3, 0x3A, 1);

    for (;;) {
        update_clear_colour(sta_frame);
        sceGsSyncPath(0, 0);
        sceGsSwapDBuff(&sta_dbuff, (int)(sta_frame & 1u));
        sceGsSyncV(0);
        sta_frame++;
    }
    return 0;
}

void sta_game_state(char *line, size_t size) {
    if (line != NULL && size > 0) {
        snprintf(line, size, "sta_bootstrap frame=%u (SLPS_252.17, STAZ 2290 entries)", sta_frame);
    }
}

void sta_game_readout(PortGameReadout *out) {
    if (out != NULL) {
        memset(out, 0, sizeof(*out));
        out->frame = sta_frame;
    }
}

void sta_game_dump(FILE *file) {
    if (file != NULL) {
        fprintf(file,
                "  \"stage\": \"sta_pc_runtime_bootstrap\",\n"
                "  \"boot_elf\": \"SLPS_252.17\",\n"
                "  \"staz_entries\": 2290,\n"
                "  \"frame\": %u\n",
                sta_frame);
    }
}
