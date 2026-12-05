#ifndef KDC_PRACTICE_H
#define KDC_PRACTICE_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
struct Ppu;
typedef struct {
    int screen; /* 0: game, 1: hole picker, 2: session pause, 3: 2P/CPU course picker */
    int row, mode, course, hole, ability;
    int editor_group;
    int pack, pack_course; /* screen 3 selection into KdcCoursePack */
    int cpu; /* 0: practice or 2P human, 1..3: CPU match difficulty */
    bool active, title, title_background, custom_match, editor_orbit;
    const char *error;
} KdcPracticeView;
enum { KDC_EDITOR_BOARD = 4, KDC_EDITOR_FILES, KDC_EDITOR_BRUSHES };
enum { KDC_PRACTICE_ABILITIES = 11 };
/* Returned by KdcPracticeGuestGlyph for characters the guest's title-menu
 * font sheet does not carry. */
#define KDC_PRACTICE_NO_GLYPH 0xffffffffu
const char *KdcPracticeAbilityName(unsigned ability);
unsigned KdcPracticeGuestGlyph(char c);
const KdcPracticeView *KdcPracticeCurrentView(void);
void KdcPracticeInitialize(void);
bool KdcPracticeFrame(uint32_t *inputs);
/* Supplies the host pointer in logical composed-frame coordinates. The state
 * is sampled once per frame; present is false outside the presented image. */
typedef struct {
    float x, y;
    int frame_width;
    bool present;
    unsigned buttons;
    float wheel_y;
    uint32_t keys;
    bool touch;
} KdcEditorInput;

enum {
    KDC_EDITOR_MOUSE_PRIMARY = 1u,
    KDC_EDITOR_MOUSE_SECONDARY = 2u,
    KDC_EDITOR_MOUSE_MIDDLE = 4u
};

enum {
    KDC_EDITOR_KEY_TOGGLE_ORBIT = 1u << 0,
    KDC_EDITOR_KEY_UNDO = 1u << 1,
    KDC_EDITOR_KEY_REDO = 1u << 2,
    KDC_EDITOR_KEY_SAVE = 1u << 3,
    KDC_EDITOR_KEY_PLAYTEST = 1u << 4,
    KDC_EDITOR_KEY_BRUSH_PREVIOUS = 1u << 5,
    KDC_EDITOR_KEY_BRUSH_NEXT = 1u << 6,
    KDC_EDITOR_KEY_GROUP_PREVIOUS = 1u << 7,
    KDC_EDITOR_KEY_GROUP_NEXT = 1u << 8,
    KDC_EDITOR_KEY_CAMERA_RESET = 1u << 9,
    KDC_EDITOR_KEY_CAMERA_LEFT = 1u << 10,
    KDC_EDITOR_KEY_CAMERA_RIGHT = 1u << 11,
    KDC_EDITOR_KEY_CAMERA_IN = 1u << 12,
    KDC_EDITOR_KEY_CAMERA_OUT = 1u << 13,
    KDC_EDITOR_KEY_RAISE = 1u << 14,
    KDC_EDITOR_KEY_LOWER = 1u << 15,
    KDC_EDITOR_KEY_CATEGORY_TERRAIN = 1u << 16,
    KDC_EDITOR_KEY_CATEGORY_TEE = 1u << 17,
    KDC_EDITOR_KEY_CATEGORY_ENEMIES = 1u << 18,
    KDC_EDITOR_KEY_CATEGORY_OBSTACLES = 1u << 19,
    KDC_EDITOR_KEY_CATEGORY_CLEAR = 1u << 20
};

void KdcPracticePointerInput(float x, float y, bool present, bool primary_down,
                             int frame_width);
void KdcPracticeEditorInput(const KdcEditorInput *input);
bool KdcPracticeSnapshotsAllowed(void);
void KdcPracticeReset(void);
void KdcPracticeStateLoaded(void);
void KdcPracticeCaptureFont(const struct Ppu *ppu);
bool KdcPracticeVisible(void);
void KdcPracticeDraw(uint8_t *dst, size_t pitch, int width, int height);
void KdcPracticeDrawHd(uint8_t *dst, size_t pitch, int width, int height, unsigned scale);
#endif
