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
    bool active, title, title_background, custom_match;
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
void KdcPracticePointerInput(float x, float y, bool present, bool primary_down,
                             int frame_width);
bool KdcPracticeSnapshotsAllowed(void);
void KdcPracticeReset(void);
void KdcPracticeStateLoaded(void);
void KdcPracticeCaptureFont(const struct Ppu *ppu);
bool KdcPracticeVisible(void);
void KdcPracticeDraw(uint8_t *dst, size_t pitch, int width, int height);
void KdcPracticeDrawHd(uint8_t *dst, size_t pitch, int width, int height, unsigned scale);
#endif
