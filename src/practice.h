#ifndef KDC_PRACTICE_H
#define KDC_PRACTICE_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
struct Ppu;
typedef struct {
    int screen; /* 0: game, 1: hole picker, 2: session pause, 3: 2P/CPU course picker */
    int row, mode, course, hole, ability;
    int pack, pack_course; /* screen 3 selection into KdcCoursePack */
    int cpu; /* 0: practice or 2P human, 1..3: CPU match difficulty */
    bool daily; /* the hole of the day, until another one is chosen */
    bool active, title, title_background, custom_match;
    const char *error;
} KdcPracticeView;
enum { KDC_EDITOR_BOARD = 4 };
enum { KDC_PRACTICE_ABILITIES = 11 };
/* Returned by KdcPracticeGuestGlyph for characters the guest's title-menu
 * font sheet does not carry. */
#define KDC_PRACTICE_NO_GLYPH 0xffffffffu
const char *KdcPracticeAbilityName(unsigned ability);
unsigned KdcPracticeGuestGlyph(char c);
const KdcPracticeView *KdcPracticeCurrentView(void);
void KdcPracticeInitialize(void);
/* Plays one hole as if it had been chosen in the picker: `mode` 0 normal, 1 extra. Only from the
 * title. */
bool KdcPracticePlay(int mode, int course, int hole, int ability, bool daily);
bool KdcPracticeOnTitle(void);
/* From the picker back to the title. */
void KdcPracticeLeave(void);
/* L and R in the pickers copy and paste share codes. `pasted` returns true when a hole is open in
 * the editor, which then shows. */
void KdcPracticeSetSharing(void (*copy)(const KdcPracticeView *view), bool (*pasted)(void));
/* A replay plays a hole of its own: keeps this session, with its place and its opponent, and takes
 * it back afterwards. */
void KdcPracticeSetAside(bool away);
bool KdcPracticeFrame(uint32_t *inputs);
/* The host's pointer, keys and typed text, sampled once per frame. Positions
 * are logical composed-frame coordinates and hold their last value while
 * present is false, outside the presented image. */
typedef struct {
    float x, y;
    int frame_width;
    float pixel_aspect; /* presented width of a frame pixel over its height */
    bool present, touch;
    unsigned buttons;
    float wheel_x, wheel_y;
    /* Two fingers: movement since the last sample and change of spread. */
    bool gesture;
    float gesture_dx, gesture_dy, gesture_zoom;
    float stick_x, stick_y; /* right stick, -1..1 */
    uint32_t keys;
    bool keyboard; /* some key is down */
    char text[16]; /* typed since the last sample: ASCII, with \b for backspace */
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
    KDC_EDITOR_KEY_PART_PREVIOUS = 1u << 5,
    KDC_EDITOR_KEY_PART_NEXT = 1u << 6,
    KDC_EDITOR_KEY_ROTATE_BACK = 1u << 7,
    KDC_EDITOR_KEY_ROTATE = 1u << 8,
    KDC_EDITOR_KEY_FIT = 1u << 9,
    KDC_EDITOR_KEY_CAMERA_LEFT = 1u << 10,
    KDC_EDITOR_KEY_CAMERA_RIGHT = 1u << 11,
    KDC_EDITOR_KEY_CAMERA_UP = 1u << 12,
    KDC_EDITOR_KEY_CAMERA_DOWN = 1u << 13,
    KDC_EDITOR_KEY_RAISE = 1u << 14,
    KDC_EDITOR_KEY_LOWER = 1u << 15,
    KDC_EDITOR_KEY_TAB_1 = 1u << 16, /* five tabs in a row */
    KDC_EDITOR_KEY_ERASE = 1u << 21,
    KDC_EDITOR_KEY_HAND = 1u << 22,
    KDC_EDITOR_KEY_BACK = 1u << 23,
    KDC_EDITOR_KEY_SUBMIT = 1u << 24,
    KDC_EDITOR_KEY_SHIFT = 1u << 25
};

void KdcPracticeEditorInput(const KdcEditorInput *input);
bool KdcPracticeSnapshotsAllowed(void);
void KdcPracticeReset(void);
void KdcPracticeStateLoaded(void);
void KdcPracticeCaptureFont(const struct Ppu *ppu);
bool KdcPracticeVisible(void);
void KdcPracticeDraw(uint8_t *dst, size_t pitch, int width, int height);
void KdcPracticeDrawHd(uint8_t *dst, size_t pitch, int width, int height, unsigned scale);
#endif
