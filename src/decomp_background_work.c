/* Work that is spread over many frames or done by other chips: the tile dissolve, the paced
 * decoder's tasks, the hardware divider and the start of the sound driver.
 *
 * A dissolve lets a picture appear or vanish pixel by pixel: each of 64 steps changes the
 * same pixel in every tile, in the order of a table, and uploads the result. Two can run at
 * once. The water uses it when it drains or comes back.
 *
 * The decoder tasks unpack a compressed stream a fixed number of bytes per frame while the
 * game runs. Type 0 only decodes. Type 1 also uploads every part as it is made. FADE_BUSY is
 * the decoder's own state: 0 when the stream has ended.
 *
 * docs/screen-and-tasks.md. */
#include "decomp_course_scenes.h"
#include "decomp_scene_memory.h"
#include "decomp_scene_ops.h"

enum {
    /* Memory and tables. */
    DECODE_STREAM = 0xa2, DECODE_STREAM_BANK = 0xa4, DECODE_OUTPUT = 0xa5,
    DECODE_OUTPUT_PLACE = 0xad, DECODE_STREAM_PLACE = 0xaf, STREAM_CHUNK = 0xb1,
    STREAM_UPLOAD_LIST = 0xb5, STREAM_VRAM = 0xb7, DISSOLVE_MODE = 0x083c,
    DISSOLVE_TILE_BYTES = 0x0840, DISSOLVE_TILES = 0x0844, DISSOLVE_SOURCE = 0x0848,
    DISSOLVE_SOURCE_BANK = 0x084c, DISSOLVE_LIST = 0x0850, DISSOLVE_STEP = 0x0854,
    DISSOLVE_LISTS = 0x4dda, DISSOLVE_LIST_BYTES = 0x4ddb, DISSOLVE_LIST_SOURCE = 0x4ddd,
    DISSOLVE_LIST_VRAM = 0x4de0, TASK_STREAM_BANK = 0x539c,
    DISSOLVE_BUFFER = 0xb746,               /* the memory of the aim preview's points */
    DISSOLVE_LIST_TEMPLATE = 0x91f7, DISSOLVE_LIST_PLACES = 0x809200,
    DISSOLVE_BUFFER_PLACES = 0x809204, DISSOLVE_ORDER = 0x809271, DISSOLVE_PIXEL_SET = 0x80931c,
    DISSOLVE_PIXEL_CLEAR = 0x80932c,

    /* Direct page. */
    DISSOLVE_SLOT_HERE = 0x40, DISSOLVE_MODE_HERE = 0x42, DISSOLVE_STEP_HERE = 0x44,
    DISSOLVE_TILES_HERE = 0x46, DISSOLVE_BYTES_HERE = 0x48, DISSOLVE_LIST_HERE = 0x4a,
    DISSOLVE_PIXEL_HERE = 0x4c, DISSOLVE_COLUMN = 0x4e, DISSOLVE_ROW = 0x50,
    DISSOLVE_SOURCE_WORD = 0x52, DISSOLVE_BUFFER_WORD = 0x54, DISSOLVE_BUFFER_HERE = 0x56,
    DISSOLVE_PLACE = 0xba,                  /* of the row, in the picture */
    DISSOLVE_PICTURE = 0xbc,                /* long pointer */

    /* Values. */
    TASK_PACED_DECODE = 0, TASK_PACED_UPLOAD = 1, TILE_BYTES_TWO_PLANES = 0x10,
    DISSOLVE_STEPS = 0x40, SOUND_DRIVER_BANK = 0x80, MOST_TILES_PLUS_ONE = 0x81,
    BOOT_START = 0xcc, UPLOAD_LIST_END = 0xff, DECODE_BYTES = 0x200,
    SOUND_DRIVER = 0xaa99, NO_SLOT = 0xffff,
};

static RecompReturn DissolvePixel(CpuState *cpu);
static RecompReturn DissolveTiles(CpuState *cpu);
static RecompReturn DissolveWord(CpuState *cpu);
static RecompReturn DivideNear(CpuState *cpu);

/* $80:9120: A = 0 to let a picture vanish, other values to let it appear. Y:X = its record:
 * bytes per tile (16 or 32), number of tiles as a word (at most $80, more hangs the game),
 * long address, VRAM word address. Returns A = the slot for DissolveStep, 0 or 2, or $FFFF
 * if both are in use. */
static RecompReturn DissolveStart(CpuState *cpu) {
    enum { RECORD = DISSOLVE_PICTURE, CLEAR_FROM = DISSOLVE_PICTURE };
    StxDp(cpu, 0x9120, RECORD);
    StyDp(cpu, 0x9122, RECORD + 2);
    /* Find a free slot; negative is free. */
    LdxImm(cpu, 0x9124, 0);
    do {
        LdyAbsX(cpu, 0x9127, DISSOLVE_SLOT);
        if (Bmi(cpu, 0x912a)) goto slot_found;
        Inx(cpu, 0x912c);
        Inx(cpu, 0x912d);
        CpxImm(cpu, 0x912e, 4);
    } while (Bcc(cpu, 0x9131));
    LdaImm(cpu, 0x9133, NO_SLOT);
    return Rtl(cpu, 0x9136);
slot_found:
    /* Take the slot and read the record. */
    StxDp(cpu, 0x9137, DISSOLVE_SLOT_HERE);
    StaAbsX(cpu, 0x9139, DISSOLVE_MODE);
    Txa(cpu, 0x913c);
    StaAbsX(cpu, 0x913d, DISSOLVE_SLOT);
    LdyImm(cpu, 0x9140, 0);
    LdaDpLongY(cpu, 0x9143, RECORD);
    AndImm(cpu, 0x9145, 0xff);
    StaAbsX(cpu, 0x9148, DISSOLVE_TILE_BYTES);
    Iny(cpu, 0x914b);
    LdaDpLongY(cpu, 0x914c, RECORD);
    CmpImm(cpu, 0x914e, MOST_TILES_PLUS_ONE);
    /* Too many tiles for the buffer: hang here. */
    while (Bcs(cpu, 0x9151)) {}
    StaAbsX(cpu, 0x9153, DISSOLVE_TILES);
    Iny(cpu, 0x9156);
    Iny(cpu, 0x9157);
    LdaDpLongY(cpu, 0x9158, RECORD);
    StaAbsX(cpu, 0x915a, DISSOLVE_SOURCE);
    Iny(cpu, 0x915d);
    Iny(cpu, 0x915e);
    LdaDpLongY(cpu, 0x915f, RECORD);
    AndImm(cpu, 0x9161, 0xff);
    StaAbsX(cpu, 0x9164, DISSOLVE_SOURCE_BANK);
    Iny(cpu, 0x9167);
    LdaDpLongY(cpu, 0x9168, RECORD);
    StaDp(cpu, 0x916a, DISSOLVE_MODE_HERE);
    /* Each slot has an upload list of its own. Start from the template. */
    LdaLongX(cpu, 0x916c, DISSOLVE_LIST_PLACES);
    StaDp(cpu, 0x9170, DISSOLVE_STEP_HERE);
    AddImm(cpu, 0x9172, DISSOLVE_LISTS);
    StaAbsX(cpu, 0x9176, DISSOLVE_LIST);
    Tay(cpu, 0x9179);
    LdaImm(cpu, 0x917a, 8);
    LdxImm(cpu, 0x917d, DISSOLVE_LIST_TEMPLATE);
    Phb(cpu, 0x9180);
    Mvn(cpu, 0x9181, 0x80, 0x7e);
    Plb(cpu, 0x9184);
    /* Size and VRAM address of the upload. */
    LdxDp(cpu, 0x9185, DISSOLVE_SLOT_HERE);
    LdaAbsX(cpu, 0x9187, DISSOLVE_TILE_BYTES);
    Xba(cpu, 0x918a);
    OraAbsX(cpu, 0x918b, DISSOLVE_TILES);
    StaLong(cpu, 0x918e, WRMPYA);
    LdyDp(cpu, 0x9192, DISSOLVE_STEP_HERE);
    LdaDp(cpu, 0x9194, DISSOLVE_MODE_HERE);
    StaAbsY(cpu, 0x9196, DISSOLVE_LIST_VRAM);
    LdaLong(cpu, 0x9199, RDMPYL);
    StaAbsY(cpu, 0x919d, DISSOLVE_LIST_BYTES);
    StaDp(cpu, 0x91a0, DISSOLVE_TILES_HERE);
    /* Each slot has a buffer of its own, $1000 bytes. */
    LdxDp(cpu, 0x91a2, DISSOLVE_SLOT_HERE);
    LdaLongX(cpu, 0x91a4, DISSOLVE_BUFFER_PLACES);
    StaDp(cpu, 0x91a8, DISSOLVE_BYTES_HERE);
    AddImm(cpu, 0x91aa, DISSOLVE_BUFFER);
    StaAbsY(cpu, 0x91ae, DISSOLVE_LIST_SOURCE);
    /* The buffer starts empty for a picture that appears, and as a copy of the picture for
     * one that vanishes. */
    LdxDp(cpu, 0x91b1, DISSOLVE_SLOT_HERE);
    LdaAbsX(cpu, 0x91b3, DISSOLVE_MODE);
    if (!Beq(cpu, 0x91b6)) {
        LdaImm(cpu, 0x91b8, DISSOLVE_BUFFER);
        AddDp(cpu, 0x91bb, DISSOLVE_BYTES_HERE);
        StaDp(cpu, 0x91be, CLEAR_FROM);
        SetDp(cpu, 0x91c0, CLEAR_FROM + 2, 0x7e);
        LdaImm(cpu, 0x91c5, 0);
        LdyDp(cpu, 0x91c8, DISSOLVE_TILES_HERE);
        Dey(cpu, 0x91ca);
        Dey(cpu, 0x91cb);
        do {
            StaDpLongY(cpu, 0x91cc, CLEAR_FROM);
            Dey(cpu, 0x91ce);
            Dey(cpu, 0x91cf);
        } while (Bpl(cpu, 0x91d0));
        Bra(cpu, 0x91d2);
    } else {
        LdaAbsX(cpu, 0x91d4, DISSOLVE_SOURCE);
        StaDp(cpu, 0x91d7, DISSOLVE_PICTURE);
        LdaAbsX(cpu, 0x91d9, DISSOLVE_SOURCE_BANK);
        StaDp(cpu, 0x91dc, DISSOLVE_PICTURE + 2);
        LdyImm(cpu, 0x91de, 0);
        LdxDp(cpu, 0x91e1, DISSOLVE_BYTES_HERE);
        do {
            LdaDpLongY(cpu, 0x91e3, DISSOLVE_PICTURE);
            StaAbsX(cpu, 0x91e5, DISSOLVE_BUFFER);
            Inx(cpu, 0x91e8);
            Inx(cpu, 0x91e9);
            Iny(cpu, 0x91ea);
            Iny(cpu, 0x91eb);
            CpyDp(cpu, 0x91ec, DISSOLVE_TILES_HERE);
        } while (Bne(cpu, 0x91ee));
    }
    LdxDp(cpu, 0x91f0, DISSOLVE_SLOT_HERE);
    StzAbsX(cpu, 0x91f2, DISSOLVE_STEP);
    Txa(cpu, 0x91f5);
    return Rtl(cpu, 0x91f6);
}

/* $80:9208: X = slot from DissolveStart. Change the next pixel of every tile and queue the
 * upload. Returns A = number of the next step, or 0 after the 64th, when the slot is free
 * again. */
static RecompReturn DissolveStep(CpuState *cpu) {
    /* Bring the state of the slot to the direct page. */
    StxDp(cpu, 0x9208, DISSOLVE_SLOT_HERE);
    LdaAbsX(cpu, 0x920a, DISSOLVE_SOURCE);
    StaDp(cpu, 0x920d, DISSOLVE_PICTURE);
    LdaAbsX(cpu, 0x920f, DISSOLVE_SOURCE_BANK);
    StaDp(cpu, 0x9212, DISSOLVE_PICTURE + 2);
    LdaAbsX(cpu, 0x9214, DISSOLVE_MODE);
    StaDp(cpu, 0x9217, DISSOLVE_MODE_HERE);
    LdaAbsX(cpu, 0x9219, DISSOLVE_TILES);
    StaDp(cpu, 0x921c, DISSOLVE_TILES_HERE);
    LdaAbsX(cpu, 0x921e, DISSOLVE_TILE_BYTES);
    StaDp(cpu, 0x9221, DISSOLVE_BYTES_HERE);
    LdaAbsX(cpu, 0x9223, DISSOLVE_LIST);
    StaDp(cpu, 0x9226, DISSOLVE_LIST_HERE);
    LdaLongX(cpu, 0x9228, DISSOLVE_BUFFER_PLACES);
    StaDp(cpu, 0x922c, DISSOLVE_BUFFER_HERE);
    LdaAbsX(cpu, 0x922e, DISSOLVE_STEP);
    StaDp(cpu, 0x9231, DISSOLVE_STEP_HERE);
    GUEST_CALL(JsrBody(cpu, 0x9233, DissolvePixel));
    /* After the last step the slot is free, and the answer is 0. */
    IncDp(cpu, 0x9236, DISSOLVE_STEP_HERE);
    LdxDp(cpu, 0x9238, DISSOLVE_SLOT_HERE);
    LdaDp(cpu, 0x923a, DISSOLVE_STEP_HERE);
    StaAbsX(cpu, 0x923c, DISSOLVE_STEP);
    CmpImm(cpu, 0x923f, DISSOLVE_STEPS);
    if (!Bne(cpu, 0x9242)) {
        SetAbsX(cpu, 0x9244, DISSOLVE_SLOT, NO_SLOT);
        LdaImm(cpu, 0x924a, 0);
    }
    return Rtl(cpu, 0x924d);
}

/* $80:924E: DISSOLVE_STEP_HERE = step. Look up which pixel of a tile it changes, change it
 * in all tiles and queue the upload list of the slot. */
static RecompReturn DissolvePixel(CpuState *cpu) {
    LdxDp(cpu, 0x924e, DISSOLVE_STEP_HERE);
    LdaLongX(cpu, 0x9250, DISSOLVE_ORDER);
    AndImm(cpu, 0x9254, 0xff);
    /* The table's number is the row times 8 plus the column; both become offsets of words. */
    StaDp(cpu, 0x9257, DISSOLVE_PIXEL_HERE);
    LsrA(cpu, 0x9259);
    LsrA(cpu, 0x925a);
    LsrA(cpu, 0x925b);
    AslA(cpu, 0x925c);
    StaDp(cpu, 0x925d, DISSOLVE_ROW);
    LdaDp(cpu, 0x925f, DISSOLVE_PIXEL_HERE);
    AndImm(cpu, 0x9261, 7);
    AslA(cpu, 0x9264);
    StaDp(cpu, 0x9265, DISSOLVE_COLUMN);
    GUEST_CALL(JsrBody(cpu, 0x9267, DissolveTiles));
    LdaDp(cpu, 0x926a, DISSOLVE_LIST_HERE);
    GUEST_CALL(JslGuest(cpu, 0x926c, AT(KdcHleUploadListQueue)));
    return Rts(cpu, 0x9270);
}

/* $80:92B1: Change one pixel, DISSOLVE_ROW and DISSOLVE_COLUMN, in every tile of the buffer:
 * in one pair of bit planes, and in the second pair too if tiles have 32 bytes. Counts
 * DISSOLVE_TILES_HERE down to 0. */
static RecompReturn DissolveTiles(CpuState *cpu) {
    for (;;) {
        /* Bytes per tile times the tile's number, plus the row: the place in the picture. */
        LdaDp(cpu, 0x92b1, DISSOLVE_TILES_HERE);
        Xba(cpu, 0x92b3);
        OraDp(cpu, 0x92b4, DISSOLVE_BYTES_HERE);
        StaLong(cpu, 0x92b6, WRMPYA);
        LdaDp(cpu, 0x92ba, DISSOLVE_ROW);
        AddLong(cpu, 0x92bc, RDMPYL);
        StaDp(cpu, 0x92c1, DISSOLVE_PLACE);
        Tay(cpu, 0x92c3);
        AddDp(cpu, 0x92c4, DISSOLVE_BUFFER_HERE);
        Tax(cpu, 0x92c7);
        LdaDpLongY(cpu, 0x92c8, DISSOLVE_PICTURE);
        StaDp(cpu, 0x92ca, DISSOLVE_SOURCE_WORD);
        LdaAbsX(cpu, 0x92cc, DISSOLVE_BUFFER);
        StaDp(cpu, 0x92cf, DISSOLVE_BUFFER_WORD);
        Phx(cpu, 0x92d1);
        GUEST_CALL(JsrBody(cpu, 0x92d2, DissolveWord));
        Plx(cpu, 0x92d5);
        StaAbsX(cpu, 0x92d6, DISSOLVE_BUFFER);
        LdaDp(cpu, 0x92d9, DISSOLVE_BYTES_HERE);
        CmpImm(cpu, 0x92db, TILE_BYTES_TWO_PLANES);
        if (!Beq(cpu, 0x92de)) {
            /* The second pair of bit planes is 16 bytes on. */
            LdaDp(cpu, 0x92e0, DISSOLVE_PLACE);
            AddImm(cpu, 0x92e2, 0x10);
            Tay(cpu, 0x92e6);
            AddDp(cpu, 0x92e7, DISSOLVE_BUFFER_HERE);
            Tax(cpu, 0x92ea);
            LdaDpLongY(cpu, 0x92eb, DISSOLVE_PICTURE);
            StaDp(cpu, 0x92ed, DISSOLVE_SOURCE_WORD);
            LdaAbsX(cpu, 0x92ef, DISSOLVE_BUFFER);
            StaDp(cpu, 0x92f2, DISSOLVE_BUFFER_WORD);
            Phx(cpu, 0x92f4);
            GUEST_CALL(JsrBody(cpu, 0x92f5, DissolveWord));
            Plx(cpu, 0x92f8);
            StaAbsX(cpu, 0x92f9, DISSOLVE_BUFFER);
        }
        DecDp(cpu, 0x92fc, DISSOLVE_TILES_HERE);
        if (Beq(cpu, 0x92fe)) break;
        JmpAbs(cpu, 0x9300);
    }
    return Rts(cpu, 0x9303);
}

/* $80:9304: DISSOLVE_SOURCE_WORD and DISSOLVE_BUFFER_WORD = one row of two bit planes.
 * Returns A = the buffer's row with the pixel of DISSOLVE_COLUMN copied from the source, or
 * removed when the picture vanishes. */
static RecompReturn DissolveWord(CpuState *cpu) {
    LdxDp(cpu, 0x9304, DISSOLVE_COLUMN);
    LdaDp(cpu, 0x9306, DISSOLVE_MODE_HERE);
    if (!Beq(cpu, 0x9308)) {
        LdaDp(cpu, 0x930a, DISSOLVE_SOURCE_WORD);
        AndLongX(cpu, 0x930c, DISSOLVE_PIXEL_SET);
        OraDp(cpu, 0x9310, DISSOLVE_BUFFER_WORD);
        return Rts(cpu, 0x9312);
    }
    LdaDp(cpu, 0x9313, DISSOLVE_SOURCE_WORD);
    AndLongX(cpu, 0x9315, DISSOLVE_PIXEL_CLEAR);
    AndDp(cpu, 0x9319, DISSOLVE_BUFFER_WORD);
    return Rts(cpu, 0x931b);
}

/* $80:A032: Start a task that decodes a stream and uploads it part by part. A = bank of the
 * stream, with the bank of the output in the high byte; X = address of the stream, Y = of
 * the output. STREAM_UPLOAD_LIST = nine bytes in bank 0 for the task's upload list,
 * STREAM_VRAM = VRAM word address, STREAM_CHUNK = bytes per frame. */
RecompReturn PacedUploadStart(CpuState *cpu) {
    enum { NEW_LIST = 0xbc /* long pointer */ };
    Rep(cpu, 0xa032, 0x30);
    Phy(cpu, 0xa034);
    Phx(cpu, 0xa035);
    Pha(cpu, 0xa036);
    GUEST_CALL(CreateTask(cpu, 0xa037, TASK_PACED_UPLOAD));
    /* Low byte of A: the bank of the stream. High byte: the data bank for the output, with
     * $7E to come back to. */
    Pla(cpu, 0xa03e);
    Tax(cpu, 0xa03f);
    AndImm(cpu, 0xa040, 0xff);
    StaAbsY(cpu, 0xa043, TASK_STREAM_BANK);
    Txa(cpu, 0xa046);
    AndImm(cpu, 0xa047, 0xff00);
    OraImm(cpu, 0xa04a, 0x7e);
    Xba(cpu, 0xa04d);
    StaAbsY(cpu, 0xa04e, TASK_OUTPUT_BANK);
    Pla(cpu, 0xa051);
    StaAbsY(cpu, 0xa052, TASK_STREAM);
    Pla(cpu, 0xa055);
    StaAbsY(cpu, 0xa056, TASK_OUTPUT);
    /* Fill in the upload list: kind 0, size, source, VRAM address, end mark. */
    Tyx(cpu, 0xa059);
    LdyImm(cpu, 0xa05a, 0);
    LdaAbs(cpu, 0xa05d, STREAM_UPLOAD_LIST);
    StaAbsX(cpu, 0xa060, TASK_UPLOAD_LIST);
    StaDp(cpu, 0xa063, NEW_LIST);
    SetDp(cpu, 0xa065, NEW_LIST + 2, 0);
    LdaImm(cpu, 0xa06a, 0);
    StaDpLongY(cpu, 0xa06d, NEW_LIST);
    Iny(cpu, 0xa06f);
    LdaAbs(cpu, 0xa070, STREAM_CHUNK);
    StaAbsX(cpu, 0xa073, TASK_PART_BYTES);
    StaDpLongY(cpu, 0xa076, NEW_LIST);
    Iny(cpu, 0xa078);
    Iny(cpu, 0xa079);
    LdaAbsX(cpu, 0xa07a, TASK_OUTPUT);
    StaDpLongY(cpu, 0xa07d, NEW_LIST);
    Iny(cpu, 0xa07f);
    Iny(cpu, 0xa080);
    LdaAbsX(cpu, 0xa081, TASK_OUTPUT_BANK);
    StaDpLongY(cpu, 0xa084, NEW_LIST);
    Iny(cpu, 0xa086);
    LdaAbs(cpu, 0xa087, STREAM_VRAM);
    StaAbsX(cpu, 0xa08a, TASK_VRAM);
    StaDpLongY(cpu, 0xa08d, NEW_LIST);
    Iny(cpu, 0xa08f);
    Iny(cpu, 0xa090);
    LdaImm(cpu, 0xa091, UPLOAD_LIST_END);
    StaDpLongY(cpu, 0xa094, NEW_LIST);
    return Rtl(cpu, 0xa096);
}

/* $80:A097: Task $01, made by PacedUploadStart. Each frame, decode STREAM_CHUNK bytes and
 * upload them behind the last ones. Three frames after the end of the stream the task ends. */
static RecompReturn PacedUploadTask(CpuState *cpu) {
    enum { FIRST_BANK = 0xb6, FIRST_OUTPUT = 0xb8, LIST = 0xbc /* long pointer */ };
    GUEST_RESUMABLE {
    /* The first part starts the decoder. */
    StzAbs(cpu, 0xa097, FADE_BUSY);
    LdxAbsY(cpu, 0xa09a, TASK_STREAM);
    LdaAbsY(cpu, 0xa09d, TASK_STREAM_BANK);
    StaDp(cpu, 0xa0a0, FIRST_BANK);
    LdaAbsY(cpu, 0xa0a2, TASK_OUTPUT);
    StaDp(cpu, 0xa0a5, FIRST_OUTPUT);
    LdaAbsY(cpu, 0xa0a7, TASK_OUTPUT_BANK);
    Pha(cpu, 0xa0aa);
    Plb(cpu, 0xa0ab);
    LdaDp(cpu, 0xa0ac, FIRST_BANK);
    LdyDp(cpu, 0xa0ae, FIRST_OUTPUT);
    GUEST_CALL(JslGuest(cpu, 0xa0b0, AT(KdcHlePacedStreamDecode)));
    Plb(cpu, 0xa0b4);
    Bra(cpu, 0xa0b5);
    goto part_made;
    for (;;) {
        /* Every later part: the decoder has one state for all tasks, so give it back what
         * this task saved. */
        LdyDp(cpu, 0xa0b7, DP_TASK);
        LdaAbsY(cpu, 0xa0b9, TASK_STREAM);
        StaAbs(cpu, 0xa0bc, DECODE_STREAM);
        LdaAbsY(cpu, 0xa0bf, TASK_STREAM_BANK);
        StaAbs(cpu, 0xa0c2, DECODE_STREAM_BANK);
        LdaAbsY(cpu, 0xa0c5, TASK_OUTPUT);
        StaAbs(cpu, 0xa0c8, DECODE_OUTPUT);
        LdaAbsY(cpu, 0xa0cb, TASK_OUTPUT_PLACE);
        StaAbs(cpu, 0xa0ce, DECODE_OUTPUT_PLACE);
        LdaAbsY(cpu, 0xa0d1, TASK_STREAM_PLACE);
        StaAbs(cpu, 0xa0d4, DECODE_STREAM_PLACE);
        LdaAbsY(cpu, 0xa0d7, TASK_PART_BYTES);
        StaAbs(cpu, 0xa0da, STREAM_CHUNK);
        LdaAbsY(cpu, 0xa0dd, TASK_DECODE_BUSY);
        StaAbs(cpu, 0xa0e0, FADE_BUSY);
        LdaAbsY(cpu, 0xa0e3, TASK_OUTPUT_BANK);
        Pha(cpu, 0xa0e6);
        Plb(cpu, 0xa0e7);
        GUEST_CALL(JslGuest(cpu, 0xa0e8, AT(KdcHlePacedStreamDecode)));
        Plb(cpu, 0xa0ec);
    part_made:
        /* Save the decoder's state and upload the part. */
        LdyDp(cpu, 0xa0ed, DP_TASK);
        LdaAbs(cpu, 0xa0ef, DECODE_OUTPUT_PLACE);
        StaAbsY(cpu, 0xa0f2, TASK_OUTPUT_PLACE);
        LdaAbs(cpu, 0xa0f5, DECODE_STREAM_PLACE);
        StaAbsY(cpu, 0xa0f8, TASK_STREAM_PLACE);
        LdaAbsY(cpu, 0xa0fb, TASK_UPLOAD_LIST);
        GUEST_CALL(JslGuest(cpu, 0xa0fe, AT(KdcHleUploadListQueue)));
        /* Move the list on to the next part. VRAM addresses count words. */
        LdxDp(cpu, 0xa102, DP_TASK);
        LdaAbsX(cpu, 0xa104, TASK_UPLOAD_LIST);
        StaDp(cpu, 0xa107, LIST);
        SetDp(cpu, 0xa109, LIST + 2, 0);
        LdyImm(cpu, 0xa10e, 3);
        LdaDpLongY(cpu, 0xa111, LIST);
        AddAbs(cpu, 0xa113, STREAM_CHUNK);
        StaDpLongY(cpu, 0xa117, LIST);
        LdyImm(cpu, 0xa119, 6);
        LdaAbs(cpu, 0xa11c, STREAM_CHUNK);
        LsrA(cpu, 0xa11f);
        Clc(cpu, 0xa120);
        AdcDpLongY(cpu, 0xa121, LIST);
        StaDpLongY(cpu, 0xa123, LIST);
        /* Go on until the decoder says that the stream has ended. */
        LdaAbs(cpu, 0xa125, FADE_BUSY);
        StaAbsX(cpu, 0xa128, TASK_DECODE_BUSY);
        if (Beq(cpu, 0xa12b)) break;
        SLEEP(0xa12d, 0);
        JmpAbs(cpu, 0xa134);
    }
    SLEEP(0xa137, 2);
    LdyDp(cpu, 0xa13e, DP_TASK);
    return JmlBody(cpu, 0xa140, KdcHleTaskFree);
    }
}

/* $80:A144: PacedDecodeStartAt with $200 bytes per frame. */
RecompReturn PacedDecodeStart(CpuState *cpu) {
    Rep(cpu, 0xa144, 0x30);
    Pha(cpu, 0xa146);
    SetAbs(cpu, 0xa147, STREAM_CHUNK, DECODE_BYTES);
    Pla(cpu, 0xa14d);
    return PacedDecodeStartAt(cpu);
}

/* $80:A14E: Start a task that decodes a stream without uploading it. A = bank of the stream,
 * with the bank of the output in the high byte; X = address of the stream, Y = of the
 * output, STREAM_CHUNK = bytes per frame. */
RecompReturn PacedDecodeStartAt(CpuState *cpu) {
    Phy(cpu, 0xa14e);
    Phx(cpu, 0xa14f);
    Pha(cpu, 0xa150);
    GUEST_CALL(CreateTask(cpu, 0xa151, TASK_PACED_DECODE));
    Pla(cpu, 0xa158);
    Tax(cpu, 0xa159);
    AndImm(cpu, 0xa15a, 0xff);
    StaAbsY(cpu, 0xa15d, TASK_STREAM_BANK);
    Txa(cpu, 0xa160);
    AndImm(cpu, 0xa161, 0xff00);
    OraImm(cpu, 0xa164, 0x7e);
    Xba(cpu, 0xa167);
    StaAbsY(cpu, 0xa168, TASK_OUTPUT_BANK);
    Pla(cpu, 0xa16b);
    StaAbsY(cpu, 0xa16c, TASK_STREAM);
    Pla(cpu, 0xa16f);
    StaAbsY(cpu, 0xa170, TASK_OUTPUT);
    LdaAbs(cpu, 0xa173, STREAM_CHUNK);
    StaAbsY(cpu, 0xa176, TASK_PART_BYTES);
    return Rtl(cpu, 0xa179);
}

/* $80:A17A: Task $00, made by PacedDecodeStart. Decode a part of the stream each frame.
 * Three frames after its end the task ends. */
static RecompReturn PacedDecodeTask(CpuState *cpu) {
    enum { FIRST_BANK = 0xb6, FIRST_OUTPUT = 0xb8 };
    GUEST_RESUMABLE {
    /* The first part starts the decoder. */
    StzAbs(cpu, 0xa17a, FADE_BUSY);
    LdxAbsY(cpu, 0xa17d, TASK_STREAM);
    LdaAbsY(cpu, 0xa180, TASK_STREAM_BANK);
    StaDp(cpu, 0xa183, FIRST_BANK);
    LdaAbsY(cpu, 0xa185, TASK_OUTPUT);
    StaDp(cpu, 0xa188, FIRST_OUTPUT);
    LdaAbsY(cpu, 0xa18a, TASK_OUTPUT_BANK);
    Pha(cpu, 0xa18d);
    Plb(cpu, 0xa18e);
    LdaDp(cpu, 0xa18f, FIRST_BANK);
    LdyDp(cpu, 0xa191, FIRST_OUTPUT);
    GUEST_CALL(JslGuest(cpu, 0xa193, AT(KdcHlePacedStreamDecode)));
    Plb(cpu, 0xa197);
    Bra(cpu, 0xa198);
    goto part_made;
    for (;;) {
        /* Every later part: give the decoder back what this task saved. */
        LdyDp(cpu, 0xa19a, DP_TASK);
        LdaAbsY(cpu, 0xa19c, TASK_STREAM);
        StaAbs(cpu, 0xa19f, DECODE_STREAM);
        LdaAbsY(cpu, 0xa1a2, TASK_STREAM_BANK);
        StaAbs(cpu, 0xa1a5, DECODE_STREAM_BANK);
        LdaAbsY(cpu, 0xa1a8, TASK_OUTPUT);
        StaAbs(cpu, 0xa1ab, DECODE_OUTPUT);
        LdaAbsY(cpu, 0xa1ae, TASK_OUTPUT_PLACE);
        StaAbs(cpu, 0xa1b1, DECODE_OUTPUT_PLACE);
        LdaAbsY(cpu, 0xa1b4, TASK_STREAM_PLACE);
        StaAbs(cpu, 0xa1b7, DECODE_STREAM_PLACE);
        LdaAbsY(cpu, 0xa1ba, TASK_PART_BYTES);
        StaAbs(cpu, 0xa1bd, STREAM_CHUNK);
        LdaAbsY(cpu, 0xa1c0, TASK_DECODE_BUSY);
        StaAbs(cpu, 0xa1c3, FADE_BUSY);
        LdaAbsY(cpu, 0xa1c6, TASK_OUTPUT_BANK);
        Pha(cpu, 0xa1c9);
        Plb(cpu, 0xa1ca);
        GUEST_CALL(JslGuest(cpu, 0xa1cb, AT(KdcHlePacedStreamDecode)));
        Plb(cpu, 0xa1cf);
    part_made:
        /* Save the decoder's state. */
        LdyDp(cpu, 0xa1d0, DP_TASK);
        LdaAbs(cpu, 0xa1d2, DECODE_OUTPUT_PLACE);
        StaAbsY(cpu, 0xa1d5, TASK_OUTPUT_PLACE);
        LdaAbs(cpu, 0xa1d8, DECODE_STREAM_PLACE);
        StaAbsY(cpu, 0xa1db, TASK_STREAM_PLACE);
        LdaAbs(cpu, 0xa1de, FADE_BUSY);
        StaAbsY(cpu, 0xa1e1, TASK_DECODE_BUSY);
        if (Beq(cpu, 0xa1e4)) break;
        SLEEP(0xa1e6, 0);
        JmpAbs(cpu, 0xa1ed);
    }
    SLEEP(0xa1f0, 2);
    LdyDp(cpu, 0xa1f7, DP_TASK);
    return JmlBody(cpu, 0xa1f9, KdcHleTaskFree);
    }
}

/* $80:A481: A = a word, X = divisor (its low byte). Returns A = quotient, X = remainder. For
 * callers in other banks. */
RecompReturn Divide(CpuState *cpu) {
    GUEST_CALL(JsrBody(cpu, 0xa481, DivideNear));
    return Rtl(cpu, 0xa484);
}

/* $80:A485: A = a word, X = divisor (its low byte). Returns A = quotient, X = remainder,
 * from the hardware divider. */
static RecompReturn DivideNear(CpuState *cpu) {
    StaLong(cpu, 0xa485, WRDIVL);
    Txa(cpu, 0xa489);
    Sep(cpu, 0xa48a, 0x20);
    StaLong(cpu, 0xa48c, WRDIVB);
    Rep(cpu, 0xa490, 0x20);
    /* The divider needs 16 cycles. */
    for (unsigned i = 0; i < 8; ++i)
        Nop(cpu, (uint16_t)(0xa492 + i));
    LdaLong(cpu, 0xa49a, RDMPYL);
    Tax(cpu, 0xa49e);
    LdaLong(cpu, 0xa49f, RDDIVL);
    return Rts(cpu, 0xa4a3);
}

/* $80:AA28: Send the sound driver to the sound processor with the protocol of its boot ROM
 * and start it. The data are blocks of size, address and bytes; a block of size 0 has the
 * start address. Returns when the driver answers with 0. */
RecompReturn SoundDriverBoot(CpuState *cpu) {
    enum { DATA = 0xa0 /* long pointer */ };
    /* The hardware registers are in bank 0. */
    Rep(cpu, 0xaa28, 0x30);
    Phb(cpu, 0xaa2a);
    Pea(cpu, 0xaa2b, 0x0000);
    Plb(cpu, 0xaa2e);
    Plb(cpu, 0xaa2f);
    LdyImm(cpu, 0xaa30, 0);
    SetDp(cpu, 0xaa33, DATA + 2, SOUND_DRIVER_BANK);
    SetDp(cpu, 0xaa38, DATA, SOUND_DRIVER);
    Sep(cpu, 0xaa3d, 0x20);
    LdaImm(cpu, 0xaa3f, BOOT_START);
    Bra(cpu, 0xaa41);
    goto next_block;
    do {
        /* Send a block, byte by byte. The processor echoes the counter of each byte. */
        LdaDpLongY(cpu, 0xaa43, DATA);
        Iny(cpu, 0xaa45);
        Xba(cpu, 0xaa46);
        LdaImm(cpu, 0xaa47, 0);
        Bra(cpu, 0xaa49);
        goto send_byte;
        do {
            Xba(cpu, 0xaa4b);
            LdaDpLongY(cpu, 0xaa4c, DATA);
            Iny(cpu, 0xaa4e);
            Xba(cpu, 0xaa4f);
            do {
                CmpAbs(cpu, 0xaa50, APU_COMMAND);
            } while (Bne(cpu, 0xaa53));
            IncA(cpu, 0xaa55);
        send_byte:
            Rep(cpu, 0xaa56, 0x20);
            StaAbs(cpu, 0xaa58, APU_COMMAND);
            Sep(cpu, 0xaa5b, 0x20);
            Dex(cpu, 0xaa5d);
        } while (Bne(cpu, 0xaa5e));
        do {
            /* Wait for the last echo, and step the counter so that it is never 0. */
            CmpAbs(cpu, 0xaa60, APU_COMMAND);
        } while (Bne(cpu, 0xaa63));
        do {
            AdcImm(cpu, 0xaa65, 3);
        } while (Beq(cpu, 0xaa67));
    next_block:
        /* The next block: its size, then its address. The overflow flag says whether it has
         * any bytes. */
        Pha(cpu, 0xaa69);
        Rep(cpu, 0xaa6a, 0x20);
        LdaDpLongY(cpu, 0xaa6c, DATA);
        Iny(cpu, 0xaa6e);
        Iny(cpu, 0xaa6f);
        Tax(cpu, 0xaa70);
        LdaDpLongY(cpu, 0xaa71, DATA);
        Iny(cpu, 0xaa73);
        Iny(cpu, 0xaa74);
        StaAbs(cpu, 0xaa75, APU_DATA);
        Sep(cpu, 0xaa78, 0x20);
        CpxImm(cpu, 0xaa7a, 1);
        LdaImm(cpu, 0xaa7d, 0);
        RolA(cpu, 0xaa7f);
        StaAbs(cpu, 0xaa80, APU_EFFECT);
        AdcImm(cpu, 0xaa83, 0x7f);
        Pla(cpu, 0xaa85);
        StaAbs(cpu, 0xaa86, APU_COMMAND);
        do {
            CmpAbs(cpu, 0xaa89, APU_COMMAND);
        } while (Bne(cpu, 0xaa8c));
    } while (Bvs(cpu, 0xaa8e));
    Rep(cpu, 0xaa90, 0x20);
    do {
        /* The driver is running when it answers 0. */
        LdaAbs(cpu, 0xaa92, APU_COMMAND);
    } while (Bne(cpu, 0xaa95));
    Plb(cpu, 0xaa97);
    return Rtl(cpu, 0xaa98);
}

const KdcRoutine kdc_background_work_routines[] = {
    { 0x809120, 3, 0, DissolveStart, NULL },
    { 0x809208, 3, 0, DissolveStep, NULL },
    { 0x80924e, 2, 0, DissolvePixel, NULL },
    { 0x8092b1, 2, 0, DissolveTiles, NULL },
    { 0x809304, 2, 0, DissolveWord, NULL },
    { 0x80a032, 3, 0, PacedUploadStart, NULL },
    { 0x80a097, 3, 0, PacedUploadTask, RESUMES(0xa134, 0xa13e) },
    { 0x80a144, 3, 0, PacedDecodeStart, NULL },
    { 0x80a14e, 3, 0, PacedDecodeStartAt, NULL },
    { 0x80a17a, 3, 0, PacedDecodeTask, RESUMES(0xa1ed, 0xa1f7) },
    { 0x80a481, 3, 0, Divide, NULL },
    { 0x80a485, 2, 0, DivideNear, NULL },
    { 0x80aa28, 3, 0, SoundDriverBoot, NULL },
};
const unsigned kdc_background_work_routine_count =
    sizeof(kdc_background_work_routines) / sizeof(kdc_background_work_routines[0]);
