/* Two sprite tasks of the menus and the title screen, and a screen that never ends,
 * $84:F9E1-$84:FFFF.
 *
 * The tasks $E6 to $E9 of that screen are in bank $85.
 *
 * docs/course-actors.md. */
#include "decomp_course_scenes.h"
#include "decomp_scene_memory.h"
#include "decomp_scene_ops.h"

enum {
    /* Memory and tables. */
    FADE_REQUEST = 0x7f, PALETTES_CHANGED = 0xa0,
    SKY_STAR_UPLOADS = 0x154d, SKY_PAGE_UPLOADS = 0x156d, CAPTION_UPLOADS = 0x159d,
    TITLE_VELOCITY_X = 0x84fab4, TITLE_VELOCITY_Y = 0x84fab6,

    /* Data for LastScreenShow; the banks are in the instructions. */
    FONT_STREAM = 0xc1f2, SKY_TILES_STREAM = 0xfb5d,
    SKY_MAPS_STREAM = 0x9fee,               /* the first tilemap and what the tasks add */
    SKY_PALETTE = 0xb129,
    SKY_TILES_LIST = 0xfbf6, SKY_MAPS_LIST = 0xfc0f,
    CAPTION_UPLOADS_START = 0xfc28, SKY_PAGE_UPLOADS_START = 0xfc49,
    SKY_STAR_UPLOADS_START = 0xfc5a,

    /* Words of a sprite over the title screen. */
    BOUNCE_NUMBER = TASK_WORD_B,

    /* Values. */
    SKY_PAGE_DONE = 1, ALL_PALETTES = 3, EDGE_LEFT = 4, EDGE_TOP = 4, MUSIC_LAST_SCREEN = 0x80,
    EDGE_BOTTOM = 0x88, TASK_SKY_COLORS = 0xe6, TASK_SKY_FLYER = 0xe7,
    TASK_SKY_STAR_SETTER = 0xe8, TASK_SKY_CAPTIONS = 0xe9, EDGE_RIGHT = 0xfc,
    FADE_IN_SLOW = 0x102, LAYOUTS_POINTER = 0x89d9, LAYOUTS_TITLE_BOUNCE = 0x89e1,
};

/* $84:F9E1: Task $04, the pointer of a menu, created at $83:B679. A loop of four pictures;
 * the menu moves it. */
static RecompReturn MenuPointerTask(CpuState *cpu) {
    GUEST_RESUMABLE {
    SetAbsY(cpu, 0xf9e1, TASK_SPRITE_BUCKET, 3);
    SetAbsY(cpu, 0xf9e7, TASK_LAYOUTS, LAYOUTS_POINTER);
    for (;;) {
        SetAbsY(cpu, 0xf9ed, TASK_ANIMATION, 0);
        SLEEP(0xf9f3, 5);
        IncTask(cpu, 0xf9fa, TASK_ANIMATION);
        SLEEP(0xf9fe, 7);
        IncTask(cpu, 0xfa05, TASK_ANIMATION);
        SLEEP(0xfa09, 7);
        IncTask(cpu, 0xfa10, TASK_ANIMATION);
        SLEEP(0xfa14, 7);
        Bra(cpu, 0xfa1b);
    }
    }
}

/* $84:FA1D: Task $03, a sprite that flies over the title screen until TITLE_MENU_OPEN.
 * BOUNCE_NUMBER = its number, 0 to 2. It starts in the middle; DEMO_NEXT and the number pick
 * its velocity. */
static RecompReturn TitleBounceTask(CpuState *cpu) {
    GUEST_RESUMABLE {
    SetAbsY(cpu, 0xfa1d, TASK_SPRITE_BUCKET, 3);
    SetAbsY(cpu, 0xfa23, TASK_LAYOUTS, LAYOUTS_TITLE_BOUNCE);
    /* Start in the middle. */
    SetAbsY(cpu, 0xfa29, TASK_SCREEN_X, 0x78);
    Tyx(cpu, 0xfa2f);
    StzAbsX(cpu, 0xfa30, TASK_SCREEN_X_FRACTION);
    SetAbsY(cpu, 0xfa33, TASK_SCREEN_Y, 0x48);
    Tyx(cpu, 0xfa39);
    StzAbsX(cpu, 0xfa3a, TASK_SCREEN_Y_FRACTION);
    SetAbsY(cpu, 0xfa3d, TASK_ANIMATION, 0);
    SetTaskDraw(cpu, 0xfa43, AT(KdcHleSpriteDrawScreen));
    /* 12 bytes for each demo, 4 for each sprite. */
    LdaAbs(cpu, 0xfa4f, DEMO_NEXT);
    OraImm(cpu, 0xfa52, 0xc00);
    StaLong(cpu, 0xfa55, WRMPYA);
    LdaAbsY(cpu, 0xfa59, BOUNCE_NUMBER);
    AslA(cpu, 0xfa5c);
    AslA(cpu, 0xfa5d);
    AddLong(cpu, 0xfa5e, RDMPYL);
    Tax(cpu, 0xfa63);
    /* X velocity, 8.8 fixed point, split into two words. */
    LdaLongX(cpu, 0xfa64, TITLE_VELOCITY_X);
    Pha(cpu, 0xfa68);
    AndImm(cpu, 0xfa69, 0xff00);
    if (!Bpl(cpu, 0xfa6c)) OraImm(cpu, 0xfa6e, 0xff);
    Xba(cpu, 0xfa71);
    StaAbsY(cpu, 0xfa72, TASK_VELOCITY_X);
    Pla(cpu, 0xfa75);
    AndImm(cpu, 0xfa76, 0xff);
    Xba(cpu, 0xfa79);
    StaAbsY(cpu, 0xfa7a, TASK_VELOCITY_X_FRACTION);
    /* The same for Y. */
    LdaLongX(cpu, 0xfa7d, TITLE_VELOCITY_Y);
    Pha(cpu, 0xfa81);
    AndImm(cpu, 0xfa82, 0xff00);
    if (!Bpl(cpu, 0xfa85)) OraImm(cpu, 0xfa87, 0xff);
    Xba(cpu, 0xfa8a);
    StaAbsY(cpu, 0xfa8b, TASK_VELOCITY_Y);
    Pla(cpu, 0xfa8e);
    AndImm(cpu, 0xfa8f, 0xff);
    Xba(cpu, 0xfa92);
    StaAbsY(cpu, 0xfa93, TASK_VELOCITY_Y_FRACTION);
    SetTaskUpdate(cpu, 0xfa96, AT(TitleBounceUpdate));
    do {
        /* Until the title screen ends. */
        SLEEP(0xfaa2, 0);
        LdaAbs(cpu, 0xfaa9, TITLE_MENU_OPEN);
    } while (Beq(cpu, 0xfaac));
    LdyDp(cpu, 0xfaae, DP_TASK);
    return JmlBody(cpu, 0xfab0, KdcHleTaskFree);
    }
}

/* $84:FAE4: Update of TitleBounceTask: turn the velocity round at the edges, X 4 to 252 and
 * Y 4 to 136. */
static RecompReturn TitleBounceUpdate(CpuState *cpu) {
    Tyx(cpu, 0xfae4);
    /* Left or right edge. */
    LdaAbsX(cpu, 0xfae5, TASK_SCREEN_X);
    CmpImm(cpu, 0xfae8, EDGE_LEFT);
    if (!Bcc(cpu, 0xfaeb)) {
        CmpImm(cpu, 0xfaed, EDGE_RIGHT);
        if (Bcc(cpu, 0xfaf0)) goto check_top_and_bottom;
    }
    LdaImm(cpu, 0xfaf2, 0);
    SubAbsX(cpu, 0xfaf5, TASK_VELOCITY_X_FRACTION);
    StaAbsX(cpu, 0xfaf9, TASK_VELOCITY_X_FRACTION);
    LdaImm(cpu, 0xfafc, 0);
    SbcAbsX(cpu, 0xfaff, TASK_VELOCITY_X);
    StaAbsX(cpu, 0xfb02, TASK_VELOCITY_X);
check_top_and_bottom:
    /* Upper or lower edge. */
    LdaAbsX(cpu, 0xfb05, TASK_SCREEN_Y);
    CmpImm(cpu, 0xfb08, EDGE_TOP);
    if (!Bcc(cpu, 0xfb0b)) {
        CmpImm(cpu, 0xfb0d, EDGE_BOTTOM);
        if (Bcc(cpu, 0xfb10)) return Rtl(cpu, 0xfb25);
    }
    LdaImm(cpu, 0xfb12, 0);
    SubAbsX(cpu, 0xfb15, TASK_VELOCITY_Y_FRACTION);
    StaAbsX(cpu, 0xfb19, TASK_VELOCITY_Y_FRACTION);
    LdaImm(cpu, 0xfb1c, 0);
    SbcAbsX(cpu, 0xfb1f, TASK_VELOCITY_Y);
    StaAbsX(cpu, 0xfb22, TASK_VELOCITY_Y);
    return Rtl(cpu, 0xfb25);
}

/* $84:FB26: A screen without an end, shown when the hole that $87:E767 plays itself is over:
 * the night sky in which Kirby sets stars (src/decomp_ending_scenes.c). Load picture, palette
 * and tiles, start music and four tasks, fade in, and wait for ever. */
static RecompReturn LastScreenShow(CpuState *cpu) {
    GUEST_RESUMABLE {
    /* A clean screen in its own display mode, without sound. */
    GUEST_CALL(JslBody(cpu, 0xfb26, SceneReset));
    LdaImm(cpu, 0xfb2a, 0x13);
    GUEST_CALL(JslBody(cpu, 0xfb2d, DisplayLayoutLoad));
    GUEST_CALL(JslGuest(cpu, 0xfb31, AT(KdcHleSoundSilence)));
    GUEST_CALL(JslGuest(cpu, 0xfb35, AT(KdcHleVolumeFull)));
    /* The font and the tiles of the sky in one upload. */
    LdaImm(cpu, 0xfb39, 0x92);
    LdxImm(cpu, 0xfb3c, FONT_STREAM);
    JSL_AWAY(0xfb3f, AT(GraphicsDecode));
    LdaImm(cpu, 0xfb43, 0x8c);
    LdxImm(cpu, 0xfb46, SKY_TILES_STREAM);
    LdyImm(cpu, 0xfb49, 0xc00);
    JSL_AWAY(0xfb4c, AT(GraphicsDecodeTo));
    GUEST_CALL(QueueUpload(cpu, 0xfb50, SKY_TILES_LIST));
    /* The tilemaps. */
    LdaImm(cpu, 0xfb57, 0x8e);
    LdxImm(cpu, 0xfb5a, SKY_MAPS_STREAM);
    JSL_AWAY(0xfb5d, AT(GraphicsDecode));
    GUEST_CALL(QueueUpload(cpu, 0xfb61, SKY_MAPS_LIST));
    /* The whole palette. */
    LdaImm(cpu, 0xfb68, 0x200);
    LdxImm(cpu, 0xfb6b, SKY_PALETTE);
    LdyImm(cpu, 0xfb6e, PALETTE);
    Phb(cpu, 0xfb71);
    Mvn(cpu, 0xfb72, 0x94, 0x00);
    Plb(cpu, 0xfb75);
    SetAbs(cpu, 0xfb76, PALETTES_CHANGED, ALL_PALETTES);
    /* The first task, and the three upload lists that the others change and queue: stars,
     * pages of the sky, captions. */
    GUEST_CALL(CreateTask(cpu, 0xfb7c, TASK_SKY_COLORS));
    Phb(cpu, 0xfb83);
    LdaImm(cpu, 0xfb84, 0x10);
    LdxImm(cpu, 0xfb87, SKY_STAR_UPLOADS_START);
    LdyImm(cpu, 0xfb8a, SKY_STAR_UPLOADS);
    Mvn(cpu, 0xfb8d, 0x84, 0x00);
    LdaImm(cpu, 0xfb90, 0x10);
    LdxImm(cpu, 0xfb93, SKY_PAGE_UPLOADS_START);
    LdyImm(cpu, 0xfb96, SKY_PAGE_UPLOADS);
    Mvn(cpu, 0xfb99, 0x84, 0x00);
    LdaImm(cpu, 0xfb9c, 0x20);
    LdxImm(cpu, 0xfb9f, CAPTION_UPLOADS_START);
    LdyImm(cpu, 0xfba2, CAPTION_UPLOADS);
    Mvn(cpu, 0xfba5, 0x84, 0x00);
    Plb(cpu, 0xfba8);
    /* Layers and color math. */
    LdaImm(cpu, 0xfba9, 0x17);
    StaLong(cpu, 0xfbac, TM);
    LdaImm(cpu, 0xfbb0, 0);
    StaLong(cpu, 0xfbb3, TMW);
    LdaImm(cpu, 0xfbb7, 0x10);
    StaLong(cpu, 0xfbba, CGWSEL);
    /* State of the tasks: their signal and the half of the tilemap in use. */
    SetAbs(cpu, 0xfbbe, SKY_STATE, SKY_PAGE_DONE);
    SetAbs(cpu, 0xfbc4, SKY_HALF, 0);
    /* Fade in slowly with the music. */
    SetAbs(cpu, 0xfbca, FADE_REQUEST, FADE_IN_SLOW);
    GUEST_CALL(PlayMusic(cpu, 0xfbd0, MUSIC_LAST_SCREEN));
    JSL_AWAY(0xfbd7, AT(ScreenFadeInWait));
    /* The other tasks. */
    GUEST_CALL(CreateTask(cpu, 0xfbdb, TASK_SKY_FLYER));
    GUEST_CALL(CreateTask(cpu, 0xfbe2, TASK_SKY_STAR_SETTER));
    GUEST_CALL(CreateTask(cpu, 0xfbe9, TASK_SKY_CAPTIONS));
    for (;;) {
        /* Nothing ends this. */
        JSL_AWAY(0xfbf0, AT(KdcFlowFrameStep));
        Bra(cpu, 0xfbf4);
    }
    }
}

const KdcRoutine kdc_title_sprites_routines[] = {
    { 0x84f9e1, 0, 0, MenuPointerTask, RESUMES(0xf9fa, 0xfa05, 0xfa10, 0xfa1b) },
    { 0x84fa1d, 3, 0, TitleBounceTask, RESUMES(0xfaa9) },
    { 0x84fae4, 3, 0, TitleBounceUpdate, NULL },
    { 0x84fb26, 0, 0, LastScreenShow, RESUMES(0xfb43, 0xfb50, 0xfb61, 0xfbdb, 0xfbf4) },
};
const unsigned kdc_title_sprites_routine_count =
    sizeof(kdc_title_sprites_routines) / sizeof(kdc_title_sprites_routines[0]);
