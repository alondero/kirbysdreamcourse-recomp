#include "course_pack.h"
#include "synthetic_ips.h"
#include "cpu_state.h"
#include "snes/interp_bridge.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifndef _WIN32
#include <unistd.h>
#endif

#define CHECK(x) do { \
    if (!(x)) { \
        fprintf(stderr, "CHECK failed: %s:%d: %s\n", __FILE__, __LINE__, #x); \
        return 1; \
    } \
} while (0)

static uint32_t redirect;
static uint32_t hook_pcs[32];
static InterpPreOpcodeHook hook_fns[32];
static unsigned hook_count;

bool interp_bridge_add_pre_opcode_hook(uint32_t pc, InterpPreOpcodeHook hook)
{
    if (hook_count >= 32) return false;
    hook_pcs[hook_count] = pc;
    hook_fns[hook_count++] = hook;
    return true;
}

void interp_bridge_pre_opcode_redirect(uint32_t pc) { redirect = pc; }

static void Fire(CpuState *cpu, uint32_t pc)
{
    redirect = 0;
    bool matched = false;
    for (unsigned i = 0; i < hook_count; ++i) {
        if (hook_pcs[i] == pc) {
            matched = true;
            hook_fns[i](cpu, pc);
            if (redirect) return;
        }
    }
    if (!matched) {
        fprintf(stderr, "No hook registered for $%06X\n", pc);
        exit(1);
    }
}

static unsigned Word(const uint8_t *ram, size_t off)
{
    return (unsigned)ram[off] | ((unsigned)ram[off + 1] << 8);
}

/* Build a minimal valid synthetic 152-hole GDC-format IPS buffer in memory. */
static bool WriteFileBytes(const char *path, const uint8_t *data, size_t size)
{
    FILE *f = fopen(path, "wb");
    if (!f) return false;
    bool ok = fwrite(data, 1u, size, f) == size;
    fclose(f);
    return ok;
}

static int TestHalDecompress(void)
{
    uint8_t out[128];
    size_t out_len = 0, consumed = 0;
    /* Raw(2: 0xAA, 0x55), RLE8(3: 0x77), RLE16(2: 0x12, 0x34), Inc(3: 0x10..0x12),
     * Backref(2 from 0: 0xAA, 0x55), BitRev(1 from 0: 0x55), Reverse(2 from 1: 0x55, 0xAA), EOF. */
    const uint8_t stream[] = {
        0x01, 0xaa, 0x55,
        0x22, 0x77,
        0x41, 0x12, 0x34,
        0x62, 0x10,
        0x81, 0x00, 0x00,
        0xa0, 0x00, 0x00,
        0xc1, 0x00, 0x01,
        0xff,
    };
    const uint8_t expected[] = {
        0xaa, 0x55, 0x77, 0x77, 0x77, 0x12, 0x34, 0x12, 0x34,
        0x10, 0x11, 0x12, 0xaa, 0x55, 0x55, 0x55, 0xaa,
    };
    CHECK(KdcHalDecompress(stream, sizeof(stream), out, sizeof(out), &out_len, &consumed));
    CHECK(out_len == sizeof(expected) && consumed == sizeof(stream));
    CHECK(memcmp(out, expected, sizeof(expected)) == 0);

    /* Reject truncated stream (no 0xFF) and out-of-bounds back-reference. */
    CHECK(!KdcHalDecompress(stream, sizeof(stream) - 1u, out, sizeof(out), NULL, NULL));
    const uint8_t bad_ref[] = {0x80, 0x00, 0x05, 0xff};
    CHECK(!KdcHalDecompress(bad_ref, sizeof(bad_ref), out, sizeof(out), NULL, NULL));
    return 0;
}

int main(int argc, char **argv)
{
    if (TestHalDecompress() != 0) return 1;

    KdcCoursePackSetRom(NULL, 0);
    KdcCoursePacksResetCatalog();
    CHECK(KdcCoursePackCount() == 2u && KdcCoursePackExternalCount() == 0u);
    CHECK(KdcCoursePackFindById("1p-normal") == 0);
    CHECK(KdcCoursePackFindById("1p-extra") == 1);
    CHECK(!KdcCoursePacksMenuEnabled());

    /* Reject malformed IPS inputs cleanly, including wrong plane lengths and
     * tees located outside the declared width x height grid. */
    char err[160] = {0};
    CHECK(!KdcCoursePackLoadIpsMemory((const uint8_t *)"NOPE", 4, "bad", err, sizeof(err)));
    size_t bad_sz = 0;
    uint8_t *bad_shape = BuildSyntheticGdcIps(&bad_sz, 28u, 0x0cu);
    CHECK(!KdcCoursePackLoadIpsMemory(bad_shape, bad_sz, "bad-shape", err, sizeof(err)));
    free(bad_shape);
    uint8_t *no_tee = BuildSyntheticGdcIps(&bad_sz, 1u, 0x00u);
    CHECK(!KdcCoursePackLoadIpsMemory(no_tee, bad_sz, "no-tee", err, sizeof(err)));
    free(no_tee);
    uint8_t *short_shape = BuildSyntheticGdcIpsEx(&bad_sz, 1u, 0x0cu, 1u, 16u, 0u, 16u, 16u);
    CHECK(!KdcCoursePackLoadIpsMemory(short_shape, bad_sz, "short-shape", err, sizeof(err)));
    free(short_shape);
    uint8_t *tee_oob = BuildSyntheticGdcIpsEx(&bad_sz, 1u, 0x0cu, 16u, 17u, 16u, 16u, 16u);
    CHECK(!KdcCoursePackLoadIpsMemory(tee_oob, bad_sz, "tee-oob", err, sizeof(err)));
    free(tee_oob);
    uint8_t *short_elev = BuildSyntheticGdcIpsEx(&bad_sz, 1u, 0x0cu, 16u, 16u, 0u, 15u, 16u);
    CHECK(!KdcCoursePackLoadIpsMemory(short_elev, bad_sz, "short-elev", err, sizeof(err)));
    free(short_elev);
    uint8_t *short_wall = BuildSyntheticGdcIpsEx(&bad_sz, 1u, 0x0cu, 16u, 16u, 0u, 16u, 15u);
    CHECK(!KdcCoursePackLoadIpsMemory(short_wall, bad_sz, "short-wall", err, sizeof(err)));
    free(short_wall);

    /* Directory scan: rejected files must not consume catalog slots. */
    if (argc >= 2 && argv[1][0]) {
        for (unsigned i = 0; i < 20u; ++i) {
            char p[512];
            snprintf(p, sizeof(p), "%s/%02u_rejected.ips", argv[1], i);
            CHECK(WriteFileBytes(p, (const uint8_t *)"PATCHEOF", 8u));
        }
        size_t valid_sz = 0;
        uint8_t *valid_ips = BuildSyntheticGdcIps(&valid_sz, 5u, 0x0cu);
        char vp[512];
        snprintf(vp, sizeof(vp), "%s/zz_valid.ips", argv[1]);
        CHECK(WriteFileBytes(vp, valid_ips, valid_sz));
        free(valid_ips);

        CHECK(KdcCoursePacksSetDropinDir(argv[1]));
        KdcCoursePacksEnsureLoaded();
        CHECK(KdcCoursePackCount() == 3u && KdcCoursePackExternalCount() == 1u);
        CHECK(KdcCoursePackFindById("gdc") == 2);
        CHECK(KdcCoursePackLoadIpsFile(vp, err, sizeof(err)));
        CHECK(KdcCoursePackCount() == 3u && KdcCoursePackExternalCount() == 1u);
        /* New contents under the same path replace the entry, except while
         * that course is being played, when nothing changes. */
        valid_ips = BuildSyntheticGdcIps(&valid_sz, 6u, 0x0cu);
        CHECK(WriteFileBytes(vp, valid_ips, valid_sz));
        free(valid_ips);
        CHECK(KdcCoursePackSelect(2u, 0u));
        CHECK(!KdcCoursePackLoadIpsFile(vp, err, sizeof(err)));
        CHECK(KdcCoursePackCount() == 3u);
        KdcCoursePackClearActive();
        CHECK(KdcCoursePackLoadIpsFile(vp, err, sizeof(err)));
        CHECK(KdcCoursePackCount() == 3u && KdcCoursePackFindById("gdc") == 2);
        /* Direct load of a non-regular path (e.g. a directory or FIFO) must fail cleanly. */
        CHECK(!KdcCoursePackLoadIpsFile(argv[1], err, sizeof(err)));
        if (argc >= 3 && argv[2][0]) {
            CHECK(!KdcCoursePackLoadIpsFile(argv[2], err, sizeof(err)));
        }

        KdcCoursePacksResetCatalog();
        CHECK(KdcCoursePackCount() == 2u && KdcCoursePackExternalCount() == 0u);

#ifndef _WIN32
        /* Long (>1024-byte) POSIX caller path with relative drop-in override:
         * resolve while in argv[3], chdir away to "/", then scan cleanly. */
        if (argc >= 4 && argv[3][0]) {
            char orig_cwd[4096];
            CHECK(getcwd(orig_cwd, sizeof(orig_cwd)) != NULL);
            CHECK(chdir(argv[3]) == 0);
            size_t long_sz = 0;
            uint8_t *long_ips = BuildSyntheticGdcIps(&long_sz, 5u, 0x0cu);
            CHECK(WriteFileBytes("packs/long_valid.ips", long_ips, long_sz));
            free(long_ips);
            CHECK(KdcCoursePacksSetDropinDir("packs"));
            CHECK(chdir("/") == 0);
            KdcCoursePacksEnsureLoaded();
            CHECK(KdcCoursePackCount() == 3u && KdcCoursePackExternalCount() == 1u);
            CHECK(KdcCoursePackFindById("gdc") == 2);
            CHECK(chdir(orig_cwd) == 0);
            KdcCoursePacksResetCatalog();
        }
#endif
    }

    /* Load valid synthetic Grump's Dream Course IPS. */
    size_t ips_sz = 0;
    uint8_t *ips = BuildSyntheticGdcIps(&ips_sz, 5u, 0x0cu);
    CHECK(KdcCoursePackLoadIpsMemory(ips, ips_sz, "synthetic.ips", err, sizeof(err)));
    free(ips);

    CHECK(KdcCoursePackCount() == 3u && KdcCoursePackExternalCount() == 1u);
    int gdc_idx = KdcCoursePackFindById("gdc");
    CHECK(gdc_idx == 2);
    const KdcCoursePack *gdc = KdcCoursePackGet((unsigned)gdc_idx);
    CHECK(gdc && gdc->external && gdc->course_count == 19u);
    CHECK(!strcmp(gdc->courses[0].name, "DANNY'S WOODS"));
    CHECK(!strcmp(gdc->courses[1].name, "BARRY & KEVIN"));
    CHECK(!strcmp(gdc->courses[11].name, "BUCKLEY B-LIST"));
    CHECK(!strcmp(gdc->courses[18].name, "TOO MUCH WATER"));
    CHECK(gdc->courses[0].palette == 9u && gdc->courses[0].anim_palette == 9u);
    CHECK(gdc->courses[0].holes[0].music_id == 0x99u);
    CHECK(gdc->courses[0].holes[1].music_id == 0x8cu);
    CHECK(gdc->courses[0].holes[2].music_id == 0x7eu);
    CHECK(gdc->courses[0].holes[3].music_id == 0x82u);
    CHECK(gdc->courses[0].holes[4].music_id == 0x9eu);

    /* Runtime injection hooks: silent when inactive. */
    KdcCoursePackInitialize();
    uint8_t ram[0x20000] = {0};
    CpuState cpu = {0};
    cpu.ram = ram;
    Fire(&cpu, 0x82b1cau);
    CHECK(redirect == 0 && ram[0x8b92] == 0);

    /* Built-in 1P Extra Course 7 (ROM course 14, map 112..119, palette 8) in 2P. */
    CHECK(KdcCoursePackSelect(1u, 6u));
    ram[0x6a5eu] = 3u; /* hole 4 -> map 115 -> (115 & 0x3F) = 51 */
    ram[0x17ffu] = 1u;
    Fire(&cpu, 0x80c168u);
    CHECK(Word(ram, 0xabb2u) == 115u && Word(ram, 0xabb4u) == 230u && Word(ram, 0xabb6u) == 345u);
    Fire(&cpu, 0x82b1cau);
    CHECK(redirect == 0); /* Built-in pack lets the USA loader run natively. */
    /* Built-in music reads $80:C9D5 from the verified runtime ROM (no-op before ROM load). */
    Fire(&cpu, 0x80c988u);
    CHECK(redirect == 0);
    uint8_t fake_rom[0x5000] = {0};
    for (unsigned i = 0; i < 64u; ++i) fake_rom[0x49d5u + i] = (uint8_t)(0x40u + i);
    KdcCoursePackSetRom(fake_rom, sizeof(fake_rom));
    Fire(&cpu, 0x80c988u);
    CHECK(redirect == 0x80c999u && cpu.A == (uint16_t)(0x40u + 51u));
    Fire(&cpu, 0x80d843u);
    CHECK(redirect == 0x80d84cu && cpu.A == 0xd8edu + 8u * 0x20u);
    Fire(&cpu, 0x86fc95u);
    CHECK(redirect == 0x86fcffu && Word(ram, 0xecebu) == 3u);

    /* External GDC pack course 0 (Danny's Woods, pal 9, theme 0, hole 0). */
    uint32_t gen_before = KdcCoursePackGeneration();
    CHECK(KdcCoursePackSelect((unsigned)gdc_idx, 0u));
    ram[0x6a5eu] = 0u;
    Fire(&cpu, 0x82b1cau);
    CHECK(redirect == 0x82b270u);
    CHECK(KdcCoursePackGeneration() > gen_before);
    CHECK(Word(ram, 0x8b92u) == 4u && Word(ram, 0x8b94u) == 4u);
    CHECK(Word(ram, 0x8b98u) == 0x80u && Word(ram, 0x8b9au) == 0x100u && Word(ram, 0x8b9cu) == 0u);
    CHECK(ram[0x6b90u] == 5u && ram[0x8390u] == 0x0cu && ram[0x7390u] == 2u && ram[0x7b90u] == 1u);
    CHECK(ram[0xa3b2u] == 0xffu);

    Fire(&cpu, 0x82b14bu);
    CHECK(redirect == 0x82b1c9u);
    CHECK(Word(ram, 0x9bb0u) == 4u);
    CHECK(Word(ram, 0x13000u) == 0x0134u && Word(ram, 0x19800u) == 0x0256u);

    Fire(&cpu, 0x80c988u);
    CHECK(redirect == 0x80c999u && cpu.A == 0x99u);
    Fire(&cpu, 0x80d843u);
    CHECK(redirect == 0x80d84cu && cpu.A == 0xda0du);
    Fire(&cpu, 0x80d85bu);
    CHECK(redirect == 0x80d864u && cpu.A == 0xdb4du);
    cpu.Y = 4u;
    Fire(&cpu, 0x8482b2u);
    CHECK(redirect == 0x8482c3u && Word(ram, 0x5420u) == 0xea50u && Word(ram, 0x54a0u) == 0xea7au);
    cpu.A = 5u;
    Fire(&cpu, 0x80d6e8u);
    CHECK(redirect == 0 && cpu.A == 0u);

    KdcCoursePackClearActive();
    CHECK(!KdcCoursePackHasActive());
    return 0;
}
