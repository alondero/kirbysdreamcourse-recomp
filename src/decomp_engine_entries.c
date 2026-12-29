/* Entries of the engine in bank $80 that nothing calls, between $80:84B1 and $80:BBD7.
 *
 * Most are doors to services that are used in another way: far entries for near routines,
 * setters for a single register, and short forms with a fixed argument. The game seems to
 * have been built from a library, and these came with it. The services themselves are in
 * src/decomp_frame_core.c, src/decomp_math.c, src/decomp_sound.c and
 * src/decomp_camera_scroll.c.
 *
 * docs/screen-and-tasks.md. */
#include "decomp_course_scenes.h"
#include "decomp_scene_memory.h"
#include "decomp_scene_ops.h"

enum {
    /* Memory and tables. */
    LAG = 0x4b, FRAME_FLAG = 0x4d, OBSEL_SHADOW = 0x82, BGMODE_SHADOW = 0x83,

    /* The part of KdcHleSoundSilence that clears the effect channels. */
    CLEAR_CHANNELS = 0xb5e3,

    /* Values. */
    FORCED_BLANK = 0x80,
};

static RecompReturn ScreenShowWait(CpuState *cpu);

/* $80:84B1: A = brightness, 0-15. Store it for the next NMI, which also ends a forced blank. */
static RecompReturn BrightnessSet(CpuState *cpu) {
    Php(cpu, 0x84b1);
    Sep(cpu, 0x84b2, 0x20);
    AndImm(cpu, 0x84b4, 0xf);
    StaDp(cpu, 0x84b6, BRIGHTNESS);
    Plp(cpu, 0x84b8);
    return Rts(cpu, 0x84b9);
}

/* $80:84D6: ScreenShowWait for callers in other banks. */
static RecompReturn ScreenShowWaitLong(CpuState *cpu) {
    GUEST_CALL(JsrBody(cpu, 0x84d6, ScreenShowWait));
    return Rtl(cpu, 0x84d9);
}

/* $80:84DA: End the forced blank and wait until the next NMI has done it. The opposite of
 * KdcHleBlankWaitLong; HDMA stays as it is. */
static RecompReturn ScreenShowWait(CpuState *cpu) {
    Php(cpu, 0x84da);
    Sep(cpu, 0x84db, 0x20);
    LdaImm(cpu, 0x84dd, FORCED_BLANK);
    TrbAbs(cpu, 0x84df, BRIGHTNESS);
    StzAbs(cpu, 0x84e2, LAG);
    do {
        /* The NMI sets the flag. */
        LdaAbs(cpu, 0x84e5, FRAME_FLAG);
    } while (Beq(cpu, 0x84e8));
    StzAbs(cpu, 0x84ea, FRAME_FLAG);
    Plp(cpu, 0x84ed);
    return Rts(cpu, 0x84ee);
}

/* $80:84EF: A = screen mode with the priority bit of background 3, 0-15. Set it in the
 * register and its shadow, and keep the tile sizes. */
static RecompReturn ScreenModeSet(CpuState *cpu) {
    Php(cpu, 0x84ef);
    Sep(cpu, 0x84f0, 0x20);
    Xba(cpu, 0x84f2);
    /* Keep the tile sizes in the high half. */
    LdaAbs(cpu, 0x84f3, BGMODE_SHADOW);
    AndImm(cpu, 0x84f6, 0xf0);
    StaAbs(cpu, 0x84f8, BGMODE_SHADOW);
    Xba(cpu, 0x84fb);
    OraAbs(cpu, 0x84fc, BGMODE_SHADOW);
    StaAbs(cpu, 0x84ff, BGMODE_SHADOW);
    StaLong(cpu, 0x8502, BGMODE);
    Plp(cpu, 0x8506);
    return Rtl(cpu, 0x8507);
}

/* $80:8508: A = code of the two sprite sizes, 0-7; X = VRAM word address of the sprite
 * tiles, a multiple of $2000. Set both in the register and its shadow. */
static RecompReturn SpriteTilesSet(CpuState *cpu) {
    enum { SIZES = 0xb6 };
    Php(cpu, 0x8508);
    Sep(cpu, 0x8509, 0x20);
    /* The sizes are in bits 5-7. */
    for (unsigned i = 0; i < 5; ++i)
        AslA(cpu, (uint16_t)(0x850b + i));
    StaDp(cpu, 0x8510, SIZES);
    Rep(cpu, 0x8512, 0x20);
    /* The address in steps of $2000 words is in bits 0-2. */
    Txa(cpu, 0x8514);
    Sep(cpu, 0x8515, 0x20);
    Xba(cpu, 0x8517);
    for (unsigned i = 0; i < 5; ++i)
        LsrA(cpu, (uint16_t)(0x8518 + i));
    OraDp(cpu, 0x851d, SIZES);
    StaAbs(cpu, 0x851f, OBSEL_SHADOW);
    StaLong(cpu, 0x8522, OBSEL);
    Plp(cpu, 0x8526);
    return Rtl(cpu, 0x8527);
}

/* $80:8528: A = distance of the second table of sprite tiles from the first, 0-3 in steps of
 * $1000 words, plus one step. Set it in the register and its shadow. */
static RecompReturn SpriteSecondTilesSet(CpuState *cpu) {
    enum { DISTANCE = 0xb6 };
    Php(cpu, 0x8528);
    Sep(cpu, 0x8529, 0x20);
    AndImm(cpu, 0x852b, 3);
    AslA(cpu, 0x852d);
    AslA(cpu, 0x852e);
    AslA(cpu, 0x852f);
    StaDp(cpu, 0x8530, DISTANCE);
    LdaAbs(cpu, 0x8532, OBSEL_SHADOW);
    AndImm(cpu, 0x8535, 0xe7);
    OraDp(cpu, 0x8537, DISTANCE);
    StaAbs(cpu, 0x8539, OBSEL_SHADOW);
    StaLong(cpu, 0x853c, OBSEL);
    Plp(cpu, 0x8540);
    return Rtl(cpu, 0x8541);
}

/* $80:A1FD: Clear FADE_BUSY, the mark of a paced decode under way, and go on in the paced
 * decoder with the caller's arguments. */
static RecompReturn PacedDecodeBegin(CpuState *cpu) {
    Pha(cpu, 0xa1fd);
    LdaImm(cpu, 0xa1fe, 0);
    StaLong(cpu, 0xa201, FADE_BUSY);
    Pla(cpu, 0xa205);
    return KdcHlePacedStreamDecode(cpu);
}

/* $80:A3E1: A, low byte = number. Returns A = its square. Goes on in the multiplication of
 * two bytes. */
static RecompReturn ByteSquare(CpuState *cpu) {
    Tax(cpu, 0xa3e1);
    return KdcHleMultiplyBytes(cpu);
}

/* $80:A4A4: A = signed number with the flags that belong to it, X = number of places.
 * Returns A shifted right by that many, and keeps its sign. */
static RecompReturn ShiftRightSigned(CpuState *cpu) {
    /* Two loops, for positive and negative numbers. */
    if (Bmi(cpu, 0xa4a4)) goto count_negative;
    Bra(cpu, 0xa4a6);
    goto count_positive;
    do {
        LsrA(cpu, 0xa4a8);
    count_positive:
        Dex(cpu, 0xa4a9);
    } while (Bpl(cpu, 0xa4aa));
    return Rtl(cpu, 0xa4ac);
    do {
        Sec(cpu, 0xa4ad);
        RorA(cpu, 0xa4ae);
    count_negative:
        Dex(cpu, 0xa4af);
    } while (Bpl(cpu, 0xa4b0));
    return Rtl(cpu, 0xa4b2);
}

/* $80:B5CA: Send 0 to the sound driver as an effect, and go on in the part of the silence
 * routine that clears the priorities and timers of the effect channels. The music plays on. */
static RecompReturn SoundEffectsStop(CpuState *cpu) {
    Sep(cpu, 0xb5ca, 0x20);
    LdaImm(cpu, 0xb5cc, 0);
    StaLong(cpu, 0xb5ce, APU_EFFECT);
    Rep(cpu, 0xb5d2, 0x20);
    Bra(cpu, 0xb5d4);
    return JumpAway(cpu, WITHIN(KdcHleSoundSilence, CLEAR_CHANNELS));
}

/* $80:BBAA: For callers in other banks: work out the first column of tiles that the camera
 * shows. */
static RecompReturn CameraColumnLong(CpuState *cpu) {
    GUEST_CALL(JsrGuest(cpu, 0xbbaa, AT(KdcHleTilemapCameraColumn)));
    return Rtl(cpu, 0xbbad);
}

/* $80:BBBF: For callers in other banks: work out the first row of tiles that the camera
 * shows. */
static RecompReturn CameraRowLong(CpuState *cpu) {
    GUEST_CALL(JsrGuest(cpu, 0xbbbf, AT(KdcHleTilemapCameraRow)));
    return Rtl(cpu, 0xbbc2);
}

/* $80:BBD4: For callers in other banks: assemble one row of the course's tilemap. */
static RecompReturn TilemapRowDrawLong(CpuState *cpu) {
    GUEST_CALL(JsrGuest(cpu, 0xbbd4, AT(KdcHleTilemapDrawRow)));
    return Rtl(cpu, 0xbbd7);
}

const KdcRoutine kdc_engine_entries_routines[] = {
    { 0x8084b1, 2, 0, BrightnessSet, NULL },
    { 0x8084d6, 3, 0, ScreenShowWaitLong, NULL },
    { 0x8084da, 2, 0, ScreenShowWait, NULL },
    { 0x8084ef, 3, 0, ScreenModeSet, NULL },
    { 0x808508, 3, 0, SpriteTilesSet, NULL },
    { 0x808528, 3, 0, SpriteSecondTilesSet, NULL },
    { 0x80a1fd, 3, 0, PacedDecodeBegin, NULL },
    { 0x80a3e1, 3, 0, ByteSquare, NULL },
    { 0x80a4a4, 3, 0, ShiftRightSigned, NULL },
    { 0x80b5ca, 0, 0, SoundEffectsStop, NULL },
    { 0x80bbaa, 3, 0, CameraColumnLong, NULL },
    { 0x80bbbf, 3, 0, CameraRowLong, NULL },
    { 0x80bbd4, 3, 0, TilemapRowDrawLong, NULL },
};
const unsigned kdc_engine_entries_routine_count =
    sizeof(kdc_engine_entries_routines) / sizeof(kdc_engine_entries_routines[0]);
