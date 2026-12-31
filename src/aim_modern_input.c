/* See aim_modern_input.h and docs/modern-aiming.md. */
#include "aim_modern_input.h"

#include "aim_controller.h"
#include "common_rtl.h"
#include "config.h"
#include "course_orbit.h"
#include "cpu_opponent.h"
#include "cpu_state.h"
#include "decomp_scene_memory.h"
#include "decomp_ball_state.h"
#include "desktop/sdl_compat.h"
#include "editor_pointer_host.h"
#include "flow_points.h"
#include "host_api.h"
#include "host_main.h"
#include "kdc_config.h"
#include "keybinds.h"
#include "launcher_settings.h"
#include "netplay/snes_netplay.h"
#include "practice.h"
#include "replay.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum {
    PHASE_LASTS = 12,              /* frames that one pass of a loop can take, with some to spare */
    TRIGGER = 8000,
    LEAST_DEAD_ZONE = 8000,        /* a direction needs a firmer push than a button */
    PADS = 2, PAD_BITS = 12,
};

extern int snes_frame_counter;

static KdcAimPhase phase;
static int phase_frame;
static KdcAimController controller;
static KdcAimModel model;
static KdcAimSample sample;
static unsigned controller_player;
static bool by_mouse;              /* what aimed last; it stays so from turn to turn */

static unsigned Word(unsigned address) { return g_ram[address] | (unsigned)g_ram[address + 1] << 8; }

bool KdcAimInputEnabled(void) { return KdcSettingsCurrent()->modern_aim != 0; }

bool KdcAimInputCenters(void)
{
#ifdef __ANDROID__
    return false;
#else
    return KdcAimInputEnabled() && KdcSettingsCurrent()->mouse_aim == KDC_MOUSE_POINT;
#endif
}

void KdcAimInputReset(void)
{
    phase = KDC_AIM_NONE;
    controller = (KdcAimController){0};
    model = (KdcAimModel){0};
    sample = (KdcAimSample){0};
}

static void Reached(CpuState *cpu, uint32_t pc)
{
    (void)cpu;
    if (!snesrecomp_host_frame_is_live()) return;
    switch (pc & 0x7fffff) {
    case KDC_SITE(KdcFlowAimFrame): case KDC_SITE(BossFrameNext): phase = KDC_AIM_TURN; break;
    case KDC_SITE(KdcFlowSpinFrame): phase = KDC_AIM_SPIN; break;
    case KDC_SITE(KdcFlowPowerFrame): phase = KDC_AIM_POWER; break;
    default: phase = KDC_AIM_NONE; return;
    }
    phase_frame = snes_frame_counter;
}

void KdcAimInputInitialize(void)
{
    static const uint32_t sites[] = {
        AT(KdcFlowAimFrame), AT(BossFrameNext), AT(KdcFlowSpinFrame), AT(KdcFlowPowerFrame),
        AT(KdcFlowShotCommitted)};
    for (unsigned i = 0; i < sizeof(sites) / sizeof(*sites); ++i)
        if (!KdcFlowOn(sites[i], Reached)) {
            fputs("Unable to register modern aiming\n", stderr);
            abort();
        }
}

/* The phase that the player on turn can act in, or none. */
static KdcAimPhase Now(void)
{
    if (!KdcAimInputEnabled() || KdcReplayIsPlaying() || KdcPracticeVisible() ||
        Word(DEMO_MODE) || Word(LESSON)) return KDC_AIM_NONE;
    const unsigned player = Word(TURN_PLAYER);
    if (player > PLAYER_2 || (player & 1) ||
        (player == PLAYER_2 && KdcCpuDifficulty() && Word(TWO_PLAYER) == 1)) return KDC_AIM_NONE;
    const unsigned passed = (unsigned)(snes_frame_counter - phase_frame);
    return passed <= PHASE_LASTS ? phase : KDC_AIM_NONE;
}

bool KdcAimInputPointing(void) { return by_mouse && Now() == KDC_AIM_TURN; }

/* ---- A script instead of hands ------------------------------------------------------- */

typedef enum { STICK, FINE, MOUSE, BUTTON, WHEEL } EventKind;
typedef struct Event { int frame; EventKind kind; double x, y; } Event;
static Event *events;
static size_t event_count, next_event;
static enum { UNREAD, NO_SCRIPT, SCRIPT, BAD_SCRIPT } script;

/* One line: a frame, then `stick X Y` (-1 to 1, y down), `fine 0|1`, `mouse X Y` (pixels of
 * the picture), `button left|right|middle 0|1` or `wheel NOTCHES`. */
static bool ParseEvent(const char *line, Event *event)
{
    char kind[16], name[16], rest[2];
    int used = 0, down;
    if (sscanf(line, "%d %15s %n", &event->frame, kind, &used) < 2 || event->frame < 0) return false;
    line += used;
    event->x = event->y = 0;
    if (!strcmp(kind, "stick") || !strcmp(kind, "mouse")) {
        event->kind = *kind == 's' ? STICK : MOUSE;
        return sscanf(line, "%lf %lf %1s", &event->x, &event->y, rest) == 2 &&
               isfinite(event->x) && isfinite(event->y) &&
               (event->kind == MOUSE || (fabs(event->x) <= 1 && fabs(event->y) <= 1));
    }
    if (!strcmp(kind, "button")) {
        event->kind = BUTTON;
        if (sscanf(line, "%15s %d %1s", name, &down, rest) != 2 || (down & ~1)) return false;
        event->x = !strcmp(name, "left") ? KDC_AIM_MOUSE_LEFT : !strcmp(name, "right") ? KDC_AIM_MOUSE_RIGHT :
                   !strcmp(name, "middle") ? KDC_AIM_MOUSE_MIDDLE : 0;
        event->y = down;
        return event->x != 0;
    }
    if (sscanf(line, "%d %1s", &down, rest) != 1) return false;
    event->x = down;
    event->kind = *kind == 'f' ? FINE : WHEEL;
    return !strcmp(kind, "fine") ? !(down & ~1) : !strcmp(kind, "wheel");
}

static void LoadScript(void)
{
    script = NO_SCRIPT;
    const char *path = getenv("KDC_AIM_INPUT_SCRIPT");
    if (!path || !*path) return;
    script = SCRIPT;
    FILE *file = fopen(path, "r");
    if (!file) script = BAD_SCRIPT;
    char line[256];
    unsigned number = 0;
    while (script == SCRIPT && fgets(line, sizeof(line), file)) {
        ++number;
        const char *text = line + strspn(line, " \t\r\n");
        if (!*text || *text == '#') continue;
        Event event;
        Event *grown = realloc(events, (event_count + 1) * sizeof(*events));
        if (grown) events = grown;
        if (!grown || !ParseEvent(text, &event) ||
            (event_count && event.frame < events[event_count - 1].frame)) { script = BAD_SCRIPT; break; }
        events[event_count++] = event;
    }
    if (file) fclose(file);
    if (script == BAD_SCRIPT)
        fprintf(stderr, "Aim script unavailable or invalid at line %u: %s; modern aiming has no input.\n",
                number, path);
}

static void RunScript(void)
{
    static int last_frame = -1;
    sample.wheel = 0;
    if (snes_frame_counter < last_frame) {                  /* a retry or a rewind */
        next_event = 0;
        sample = (KdcAimSample){0};
    }
    last_frame = snes_frame_counter;
    sample.dead_zone = LEAST_DEAD_ZONE / 32767.0;
    for (; next_event < event_count && events[next_event].frame <= snes_frame_counter; ++next_event) {
        const Event *event = &events[next_event];
        switch (event->kind) {
        case STICK: sample.stick_x = event->x; sample.stick_y = event->y; break;
        case FINE: sample.fine = event->x != 0; break;
        case MOUSE: sample.mouse = true; sample.mouse_x = event->x; sample.mouse_y = event->y; break;
        case BUTTON:
            if (event->y) sample.mouse_buttons |= (unsigned)event->x;
            else sample.mouse_buttons &= ~(unsigned)event->x;
            break;
        case WHEEL: sample.wheel += (int)event->x; break;
        }
    }
}

/* ---- Hands --------------------------------------------------------------------------- */

static bool ShiftHeld(void)
{
    const uint8_t *keys = snesrecomp_sdl_get_keyboard_state();
    static const SDL_Scancode shifts[] = {SDL_SCANCODE_LSHIFT, SDL_SCANCODE_RSHIFT};
    for (unsigned i = 0; keys && i < 2; ++i) {
        if (!keys[shifts[i]]) continue;
        /* Bound to a button of the pad (Select by default), it is that. */
        bool bound = false;
        for (int player = 0; player < kSnesHostPadSeats; ++player)
            for (int button = 0; g_config.player_src[player] == 1 && button < keybinds_button_count(); ++button)
                bound |= keybinds_get_button(player + 1, button) == shifts[i];
        if (!bound) return true;
    }
    return false;
}

static void ReadHands(unsigned seat, bool active)
{
    SnesDesktopAnalogInput pad;
    KdcPlayPointer pointer;
    sample = (KdcAimSample){0};
    if (active && snesrecomp_desktop_analog_input((int)seat, &pad)) {
        sample.stick_x = fmax(-1, pad.left_x / 32767.0);
        sample.stick_y = fmax(-1, pad.left_y / 32767.0);
        sample.dead_zone = fmax(LEAST_DEAD_ZONE, g_config.gamepad_deadzone) / 32767.0;
        sample.stick_buttons = pad.left_buttons;
        sample.fine = pad.left_trigger > TRIGGER;
    }
#ifdef __ANDROID__
    const bool mouse = false;      /* touches are for the controls on the screen */
#else
    const bool mouse = active && KdcSettingsCurrent()->mouse_aim != KDC_MOUSE_OFF;
#endif
    if (KdcPlayPointerSample(mouse, &pointer)) {
        sample.mouse = pointer.present;
        sample.mouse_x = pointer.x;
        sample.mouse_y = pointer.y;
        sample.mouse_buttons = pointer.buttons;            /* the same bits as the editor's */
        sample.wheel = pointer.wheel;
    }
    if (active) sample.fine |= ShiftHeld();
}

/* The host's order of buttons (B Y Select Start Up Down Left Right A X L R from bit 0) and
 * the console's. */
static unsigned ToConsole(unsigned pad)
{
    static const uint16_t bits[PAD_BITS] = {
        KDC_PAD_B, KDC_PAD_Y, KDC_PAD_SELECT, KDC_PAD_START, KDC_PAD_UP, KDC_PAD_DOWN, KDC_PAD_LEFT,
        KDC_PAD_RIGHT, KDC_PAD_A, KDC_PAD_X, KDC_PAD_L, KDC_PAD_R};
    unsigned out = 0;
    for (unsigned i = 0; i < PAD_BITS; ++i) if (pad >> i & 1) out |= bits[i];
    return out;
}

static unsigned ToHost(unsigned pad)
{
    unsigned out = 0;
    for (unsigned i = 0; i < PAD_BITS; ++i) if (pad & ToConsole(1u << i)) out |= 1u << i;
    return out;
}

void KdcAimInputSample(void)
{
    if (script == UNREAD) LoadScript();
    const bool active = Now() != KDC_AIM_NONE;
    if (script != NO_SCRIPT) {
        if (script == SCRIPT) RunScript();
        return;
    }
    static bool was_active;
    if (!active && !was_active) return;
    was_active = active;
    const int local = snes_netplay_local_slot();
    ReadHands(local >= 0 ? (unsigned)local : Word(TURN_PLAYER) / 2, active && snesrecomp_desktop_input_active());
}

static unsigned Control(unsigned pad, bool late)
{
    static const int loft_of_path[] = {1, 0, 2};            /* by PREVIEW_KIND: roll, flight, bounces */
    const KdcSettings *settings = KdcSettingsCurrent();
    const KdcAimOptions options = {.mouse = settings->mouse_aim, .wheel = settings->mouse_wheel};
    KdcAimContext context = {
        .phase = Now(), .settled = true,
        .busy = Word(MENU_OPEN) || Word(SPIN_OPEN) || Word(LOOKING),
        .state = {.angle = (int)Word(AIM_ANGLE) % KDC_AIM_CIRCLE, .repeat = (int)Word(TURN_REPEAT),
                  .held = Word(PAD_HELD)},
        .loft = loft_of_path[Word(PREVIEW_KIND) % 3],
        .width = snesrecomp_desktop_frame_width(), .height = snesrecomp_desktop_frame_height(),
    };
    const unsigned player = Word(TURN_PLAYER);
    if (player != controller_player) {
        controller = (KdcAimController){0};
        model = (KdcAimModel){0};
        controller_player = player;
    }
    if (context.phase == KDC_AIM_NONE && controller.phase == KDC_AIM_NONE) return pad;
    if (context.phase == KDC_AIM_TURN)
        context.have_view = KdcOrbitAimView(context.width, context.height, KdcAimInputCenters(),
                                            &context.view, context.ball);
    if (late) KdcAimModelRead(&model, &context);
    KdcAimSample console = sample;
    console.stick_buttons = ToConsole(sample.stick_buttons);
    const unsigned out = KdcAimControl(&controller, &options, &context, &console, ToConsole(pad));
    if (late) KdcAimModelWrite(&model, out);
    if (controller.by == KDC_AIM_BY_MOUSE) by_mouse = true;
    else if (controller.by == KDC_AIM_BY_STICK || (pad && context.phase == KDC_AIM_TURN && !controller.confirm))
        by_mouse = false;
    if (KdcOrbitEnabled()) {
        KdcOrbitDrag(controller.drag_x, controller.drag_y, context.width, context.height, controller.zoom);
        if (controller.reset_view) KdcOrbitMove(KDC_MOVE_HOME);
    }
    return ToHost(out);
}

void KdcAimInputFrame(uint32_t *inputs)
{
    if (!KdcAimInputEnabled() || snes_netplay_local_slot() >= 0 || !snesrecomp_host_frame_is_live()) return;
    const unsigned seat = Word(TURN_PLAYER) / 2;
    if (seat >= PADS) return;
    const unsigned shift = seat * PAD_BITS, mask = (1u << PAD_BITS) - 1;
    const unsigned pad = *inputs >> shift & mask;
    *inputs = (*inputs & ~(mask << shift)) | Control(pad, false) << shift;
}

uint16_t KdcAimInputNetplay(unsigned player, uint16_t pad)
{
    if (!KdcAimInputEnabled() || Word(TURN_PLAYER) / 2 != player) return pad;
    return (uint16_t)Control(pad, true);
}
