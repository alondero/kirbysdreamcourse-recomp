/* The actor engine, $80:933C-$80:9F0B: small scripts that move and draw actors.
 *
 * An actor is a sprite with a place in three axes, a velocity, a pose and up to four
 * callbacks. One or more threads run its script, a list of opcodes with their operands. A
 * thread runs until an opcode sets a delay. There are 16 actors and 32 threads, both kept in
 * linked lists; slots and links are even numbers.
 *
 * The course uses the engine for only four actors: the two balls (slots 0 and 2) and their
 * shadows (slots 4 and 6). The four backgrounds that the engine can move stay at rest:
 * nothing copies them to the scroll registers.
 *
 * docs/actor-engine.md. */
#include "decomp_course_scenes.h"
#include "decomp_scene_memory.h"
#include "decomp_scene_ops.h"

enum {
    /* Memory and tables. */
    ACTOR_NEW_Z = 0x0864,
    ACTOR_FIRST = 0x086c,
    ACTOR_FREE = 0x086e, ACTOR_THREAD_FREE = 0x0870, ACTOR_NEXT_TO_RUN = 0x0872,
    THREAD_NEXT_TO_RUN = 0x0874, ACTOR_CALL = 0x0876, ACTOR_CALL_BANK = 0x0878,
    ACTOR_FRAME_CALLBACK = 0x087a, ACTOR_BACKGROUND_CALLBACK = 0x087c,
    ACTOR_NEXT = 0x089e, ACTOR_THREAD = 0x08be,
    ACTOR_Z = 0x095e, ACTOR_X_FRACTION = 0x097e,
    ACTOR_Y_FRACTION = 0x099e, ACTOR_Z_FRACTION = 0x09be, ACTOR_VELOCITY_X = 0x09de,
    ACTOR_VELOCITY_Y = 0x09fe, ACTOR_VELOCITY_Z = 0x0a1e, ACTOR_VELOCITY_X_FRACTION = 0x0a3e,
    ACTOR_VELOCITY_Y_FRACTION = 0x0a5e, ACTOR_VELOCITY_Z_FRACTION = 0x0a7e,
    ACTOR_VARIABLE_A = 0x0a9e, ACTOR_UPDATE = 0x0b3e, ACTOR_UPDATE_BANK = 0x0b5e,
    ACTOR_PLACE_CALLBACK = 0x0bde,
    ACTOR_DRAW_CALLBACK = 0x0bfe, ACTOR_MOVE_CALLBACK = 0x0c1e, THREAD_NEXT = 0x0c3e,
    THREAD_STACK_DEPTH = 0x0c7e, THREAD_DELAY = 0x0cbe, THREAD_SCRIPT = 0x0cfe,
    THREAD_SCRIPT_BANK = 0x0d3e, THREAD_RESULT = 0x0d7e,
    ACTOR_BACKGROUND_X_FRACTION = 0x0fce,
    ACTOR_BACKGROUND_Y_FRACTION = 0x0fd6, ACTOR_BACKGROUND_VELOCITY_X = 0x0fde,
    ACTOR_BACKGROUND_VELOCITY_Y = 0x0fe6, ACTOR_BACKGROUND_VELOCITY_X_FRACTION = 0x0fee,
    ACTOR_BACKGROUND_VELOCITY_Y_FRACTION = 0x0ff6, ACTOR_CURRENT = 0x1000,
    ACTOR_OPCODES = 0x95b6, ACTOR_SHORT_OPCODES = 0x9630,
    ACTOR_OPERATORS = 0x809b10, ACTOR_VARIABLES = 0x809b4c, ACTOR_SCRIPTS = 0x809f0c,
    ACTOR_SCRIPT_BANKS = 0x809f0e,

    /* Direct page. */
    SCRIPT_BASE = 0xd0, SCRIPT_BANK_HERE = 0xd2, THREAD_STACK = 0xd4,
    THREAD_STACK_BANK = 0xd6,               /* cleared, but the stack is read in the data bank */
    SCRIPT_ACTOR = 0xd8,
    SCRIPT_THREAD = 0xda, SCRIPT_POINTER = 0xdc, SCRIPT_POINTER_BANK = 0xde,
    SCRIPT_OPERAND = 0xe0, SCRIPT_KEPT_PLACE = 0xe4, SEARCHED_ACTOR = 0xee,
    SEARCHED_THREAD = 0xf0,

    /* Values. */
    LAST_ACTOR = 0x1e, LAST_THREAD = 0x3e,
    HELD_SLOTS = 0x14, ACTOR_SLOTS_END = 0x20, FIRST_SHORT_OPCODE = 0x70, POSE_HIDDEN = 0xff,
    THREAD_STACKS = 0xdbe, HALF_PIXEL = 0x8000, ACTOR_IDLE_RTL = 0x94c6,
    ACTOR_BACKGROUNDS_IDLE = 0x9da8, ACTOR_MOVE = 0x9e33, ACTOR_PLACE = 0x9e5c,
    ACTOR_DRAW = 0x9e8e, ACTOR_FRAME_IDLE = 0x9f0b, ACTOR_NONE = 0xffff, THREAD_ENDED = 0xffff,
};

static RecompReturn ActorScriptStart(CpuState *cpu);
static RecompReturn ActorThreadStart(CpuState *cpu);
static RecompReturn ActorLoopPush(CpuState *cpu);
static RecompReturn ActorTableJump(CpuState *cpu);
static RecompReturn ActorOpEndThread(CpuState *cpu);
static RecompReturn ActorThreadEnd(CpuState *cpu);
static RecompReturn ActorWordChange(CpuState *cpu);
static RecompReturn ActorLoopLeave(CpuState *cpu);
static RecompReturn ActorTake(CpuState *cpu);
static RecompReturn ActorFree(CpuState *cpu);
static RecompReturn ActorAppend(CpuState *cpu);
static RecompReturn ActorUnlink(CpuState *cpu);
static RecompReturn ActorRelease(CpuState *cpu);
static RecompReturn ActorThreadsFree(CpuState *cpu);
static RecompReturn ActorBefore(CpuState *cpu);
static RecompReturn ActorThreadTake(CpuState *cpu);
static RecompReturn ActorThreadFree(CpuState *cpu);
static RecompReturn ActorThreadUnlink(CpuState *cpu);
static RecompReturn ActorThreadBefore(CpuState *cpu);
static RecompReturn ActorUpdateClear(CpuState *cpu);

/* $80:933C: Free all actors and threads, stop the backgrounds of the engine, and set the
 * default callbacks. SPRITES_HELD becomes -1 (draw all) and all sixteen actor slots are
 * allowed. */
RecompReturn ActorsReset(CpuState *cpu) {
    SetAbs(cpu, 0x933c, ACTOR_FRAME_CALLBACK, ACTOR_FRAME_IDLE);
    SetAbs(cpu, 0x9342, ACTOR_BACKGROUND_CALLBACK, ACTOR_BACKGROUNDS_IDLE);
    /* No script in any slot, no active actor. */
    LdxImm(cpu, 0x9348, 0x1f);
    LdaImm(cpu, 0x934b, ACTOR_NONE);
    do {
        StaAbsX(cpu, 0x934e, ACTOR_SCRIPT);
        Dex(cpu, 0x9351);
    } while (Bpl(cpu, 0x9352));
    LdxImm(cpu, 0x9354, ACTOR_NONE);
    StxAbs(cpu, 0x9357, ACTOR_FIRST);
    StxAbs(cpu, 0x935a, ACTOR_NEXT + LAST_ACTOR);
    StxAbs(cpu, 0x935d, THREAD_NEXT + LAST_THREAD);
    /* Chain all actors into the free list, from slot 0 up. The last word is already the end
     * mark. */
    Inx(cpu, 0x9360);
    StxAbs(cpu, 0x9361, ACTOR_FREE);
    StxAbs(cpu, 0x9364, ACTOR_THREAD_FREE);
    Clc(cpu, 0x9367);
    LdxImm(cpu, 0x9368, 0x1c);
    do {
        Txa(cpu, 0x936b);
        AdcImm(cpu, 0x936c, 2);
        StaAbsX(cpu, 0x936f, ACTOR_NEXT);
        Dex(cpu, 0x9372);
        Dex(cpu, 0x9373);
    } while (Bpl(cpu, 0x9374));
    /* The same for the threads. */
    LdxImm(cpu, 0x9376, 0x3c);
    do {
        Txa(cpu, 0x9379);
        AdcImm(cpu, 0x937a, 2);
        StaAbsX(cpu, 0x937d, THREAD_NEXT);
        Dex(cpu, 0x9380);
        Dex(cpu, 0x9381);
    } while (Bpl(cpu, 0x9382));
    /* Again no script in any slot. */
    LdxImm(cpu, 0x9384, 0x1e);
    LdaImm(cpu, 0x9387, ACTOR_NONE);
    do {
        StaAbsX(cpu, 0x938a, ACTOR_SCRIPT);
        Dex(cpu, 0x938d);
        Dex(cpu, 0x938e);
    } while (Bpl(cpu, 0x938f));
    /* Clear the four backgrounds and the drawing order of the balls and their shadows. */
    LdxImm(cpu, 0x9391, 6);
    do {
        StzAbsX(cpu, 0x9394, ACTOR_BACKGROUND_X_FRACTION);
        StzAbsX(cpu, 0x9397, ACTOR_BACKGROUND_Y_FRACTION);
        StzAbsX(cpu, 0x939a, ACTOR_BACKGROUND_VELOCITY_X);
        StzAbsX(cpu, 0x939d, ACTOR_BACKGROUND_VELOCITY_X_FRACTION);
        StzAbsX(cpu, 0x93a0, ACTOR_BACKGROUND_VELOCITY_Y);
        StzAbsX(cpu, 0x93a3, ACTOR_BACKGROUND_VELOCITY_Y_FRACTION);
        StzAbsX(cpu, 0x93a6, ACTOR_BACKGROUND_X);
        StzAbsX(cpu, 0x93a9, ACTOR_BACKGROUND_Y);
        StzAbsX(cpu, 0x93ac, BALL_BUCKET);
        Dex(cpu, 0x93af);
        Dex(cpu, 0x93b0);
    } while (Bpl(cpu, 0x93b1));
    /* Draw all actors; new ones may take any slot. */
    SetAbs(cpu, 0x93b3, SPRITES_HELD, ACTOR_NONE);
    StzAbs(cpu, 0x93b9, ACTOR_SLOT_FIRST);
    SetAbs(cpu, 0x93bc, ACTOR_SLOT_LIMIT, ACTOR_SLOTS_END);
    return Rtl(cpu, 0x93c2);
}

/* $80:93C3: A = number of a script, X and Y = place. Create an actor like ActorCreate, with
 * Z, drawing order and variables 0, in any slot below the limit. No caller was found. */
static RecompReturn ActorCreateDefault(CpuState *cpu) {
    Pha(cpu, 0x93c3);
    StzAbs(cpu, 0x93c4, ACTOR_NEW_Z);
    for (unsigned i = 0; i < 4; ++i)
        StzAbs(cpu, (uint16_t)(0x93c7 + 3 * i), (uint16_t)(ACTOR_NEW_VARIABLE_A + 2 * i));
    StzAbs(cpu, 0x93d3, ACTOR_NEW_BUCKET);
    SetAbs(cpu, 0x93d6, ACTOR_SLOT_LIMIT, ACTOR_SLOTS_END);
    Pla(cpu, 0x93dc);
    return ActorCreate(cpu);
}

/* $80:93DD: A = number of a script, X and Y = place, ACTOR_NEW_Z, ACTOR_NEW_BUCKET and four
 * ACTOR_NEW_VARIABLE words = the rest. Take a free actor in the allowed slots, give it one
 * thread at the start of the script and put it at the end of the list. Returns A = its slot
 * (even, 0-30), or $FFFF when none is free. */
RecompReturn ActorCreate(CpuState *cpu) {
    Pha(cpu, 0x93dd);
    Phy(cpu, 0x93de);
    Phx(cpu, 0x93df);
    GUEST_CALL(JsrBody(cpu, 0x93e0, ActorTake));
    if (!Bcc(cpu, 0x93e3)) {
        /* No free actor or thread: return with none. */
        Pla(cpu, 0x93e5);
        Pla(cpu, 0x93e6);
        Pla(cpu, 0x93e7);
        LdaImm(cpu, 0x93e8, ACTOR_NONE);
        return Rtl(cpu, 0x93eb);
    }
    /* One thread, the default callbacks, and the caller's variables. */
    GUEST_CALL(JsrBody(cpu, 0x93ec, ActorThreadTake));
    Tya(cpu, 0x93ef);
    StaAbsX(cpu, 0x93f0, ACTOR_THREAD);
    SetAbsY(cpu, 0x93f3, THREAD_NEXT, ACTOR_NONE);
    SetAbsX(cpu, 0x93f9, ACTOR_MOVE_CALLBACK, ACTOR_MOVE);
    SetAbsX(cpu, 0x93ff, ACTOR_PLACE_CALLBACK, ACTOR_PLACE);
    SetAbsX(cpu, 0x9405, ACTOR_DRAW_CALLBACK, ACTOR_DRAW);
    for (unsigned i = 0; i < 4; ++i) {
        LdaAbs(cpu, (uint16_t)(0x940b + 6 * i), (uint16_t)(ACTOR_NEW_VARIABLE_A + 2 * i));
        StaAbsX(cpu, (uint16_t)(0x940e + 6 * i), (uint16_t)(ACTOR_VARIABLE_A + 32 * i));
    }
    /* The drawing order, and the place in the middle of the pixel. */
    LdaAbs(cpu, 0x9423, ACTOR_NEW_BUCKET);
    StaAbsX(cpu, 0x9426, BALL_BUCKET);
    SetAbsX(cpu, 0x9429, ACTOR_X_FRACTION, HALF_PIXEL);
    StaAbsX(cpu, 0x942f, ACTOR_Y_FRACTION);
    StaAbsX(cpu, 0x9432, ACTOR_Z_FRACTION);
    Pla(cpu, 0x9435);
    StaAbsX(cpu, 0x9436, ACTOR_X);
    StaAbsX(cpu, 0x9439, ACTOR_SCREEN_X);
    Pla(cpu, 0x943c);
    StaAbsX(cpu, 0x943d, ACTOR_Y);
    StaAbsX(cpu, 0x9440, ACTOR_SCREEN_Y);
    LdaAbs(cpu, 0x9443, ACTOR_NEW_Z);
    StaAbsX(cpu, 0x9446, ACTOR_Z);
    /* Into the active list, behind all others. */
    GUEST_CALL(JsrBody(cpu, 0x9449, ActorAppend));
    Pla(cpu, 0x944c);
    Bra(cpu, 0x944d);
    return ActorScriptStart(cpu);
}

/* $80:944F: A = number of a script, X = actor. Free the actor's threads, take a new one and
 * start the script from its beginning in ActorScriptStart. No caller was found. */
static RecompReturn ActorScriptRestart(CpuState *cpu) {
    Pha(cpu, 0x944f);
    GUEST_CALL(JsrBody(cpu, 0x9450, ActorThreadsFree));
    GUEST_CALL(JsrBody(cpu, 0x9453, ActorThreadTake));
    Tya(cpu, 0x9456);
    StaAbsX(cpu, 0x9457, ACTOR_THREAD);
    SetAbsY(cpu, 0x945a, THREAD_NEXT, ACTOR_NONE);
    Pla(cpu, 0x9460);
    return ActorScriptStart(cpu);
}

/* $80:9461: The rest of ActorScriptRestart and of ActorCreate: A = script, X = actor with
 * one thread. Store the number, look up the address, hide the actor, stop it and start the
 * thread. */
static RecompReturn ActorScriptStart(CpuState *cpu) {
    /* The script's address and bank, three bytes per script. */
    StaAbsX(cpu, 0x9461, ACTOR_SCRIPT);
    Phx(cpu, 0x9464);
    AslA(cpu, 0x9465);
    /* Three bytes for each script. */
    AdcAbsX(cpu, 0x9466, ACTOR_SCRIPT);
    Txy(cpu, 0x9469);
    Tax(cpu, 0x946a);
    LdaLongX(cpu, 0x946b, ACTOR_SCRIPT_BANKS);
    Tay(cpu, 0x946f);
    LdaLongX(cpu, 0x9470, ACTOR_SCRIPTS);
    Plx(cpu, 0x9474);
    /* Hidden and at rest until the script says otherwise. */
    StzAbsX(cpu, 0x9475, ACTOR_POSE);
    DecAbsX(cpu, 0x9478, ACTOR_POSE);
    for (unsigned i = 0; i < 3; ++i) {
        StzAbsX(cpu, (uint16_t)(0x947b + 6 * i), (uint16_t)(ACTOR_VELOCITY_X_FRACTION + 32 * i));
        StzAbsX(cpu, (uint16_t)(0x947e + 6 * i), (uint16_t)(ACTOR_VELOCITY_X + 32 * i));
    }
    Bra(cpu, 0x948d);
    return ActorThreadStart(cpu);
}

/* $80:948F: A = address and Y = bank of a script, X = actor. Free the actor's threads and
 * run this script in a new one; pose and velocity stay. Hangs the game if the slot is free.
 * No caller was found. */
static RecompReturn ActorScriptReplace(CpuState *cpu) {
    Phy(cpu, 0x948f);
    Pha(cpu, 0x9490);
    LdaAbsX(cpu, 0x9491, ACTOR_SCRIPT);
    if (!Bpl(cpu, 0x9494)) return Halt(cpu, 0x9496);
    GUEST_CALL(JsrBody(cpu, 0x9498, ActorThreadsFree));
    GUEST_CALL(JsrBody(cpu, 0x949b, ActorThreadTake));
    Tya(cpu, 0x949e);
    StaAbsX(cpu, 0x949f, ACTOR_THREAD);
    SetAbsY(cpu, 0x94a2, THREAD_NEXT, ACTOR_NONE);
    Pla(cpu, 0x94a8);
    Ply(cpu, 0x94a9);
    return ActorThreadStart(cpu);
}

/* $80:94AA: The rest of the three routines before: A = address and Y = bank of the script, X
 * = actor. Start its only thread there, without a delay and with an empty stack, and drop
 * the update callback. Returns A = actor and carry clear. */
static RecompReturn ActorThreadStart(CpuState *cpu) {
    /* No update callback; the thread starts at the script at once, with an empty stack. */
    Phy(cpu, 0x94aa);
    Pha(cpu, 0x94ab);
    GUEST_CALL(JsrBody(cpu, 0x94ac, ActorUpdateClear));
    Txy(cpu, 0x94af);
    LdxAbsY(cpu, 0x94b0, ACTOR_THREAD);
    Pla(cpu, 0x94b3);
    StaAbsX(cpu, 0x94b4, THREAD_SCRIPT);
    Pla(cpu, 0x94b7);
    AndImm(cpu, 0x94b8, 0xff);
    StaAbsX(cpu, 0x94bb, THREAD_SCRIPT_BANK);
    StzAbsX(cpu, 0x94be, THREAD_DELAY);
    StzAbsX(cpu, 0x94c1, THREAD_STACK_DEPTH);
    Tya(cpu, 0x94c4);
    Clc(cpu, 0x94c5);
    return Rtl(cpu, 0x94c6);
}

/* $80:94C7: One frame of all actors: run the scripts of every actor, the background and
 * frame callbacks, and then move, place, update and draw each one. While SPRITES_HELD is not
 * negative, slots below $14 are not drawn. */
static RecompReturn ActorsRun(CpuState *cpu) {
    GUEST_RESUMABLE {
    Rep(cpu, 0x94c7, 0x30);
    Rep(cpu, 0x94c9, 0x20);
    LdxAbs(cpu, 0x94cb, ACTOR_FIRST);
    if (!Bpl(cpu, 0x94ce)) {
        JmpAbs(cpu, 0x94d0);
    } else {
        /* First the scripts. The successor is kept, for a script may free its own actor. */
        StzDp(cpu, 0x94d3, SCRIPT_BASE);
        StzDp(cpu, 0x94d5, THREAD_STACK_BANK);
        do {
            StxDp(cpu, 0x94d7, SCRIPT_ACTOR);
            StxAbs(cpu, 0x94d9, ACTOR_CURRENT);
            LdaAbsX(cpu, 0x94dc, ACTOR_NEXT);
            StaAbs(cpu, 0x94df, ACTOR_NEXT_TO_RUN);
            JSR_AWAY(0x94e2, AT(ActorThreadsRun));
            LdxAbs(cpu, 0x94e5, ACTOR_NEXT_TO_RUN);
        } while (Bpl(cpu, 0x94e8));
        /* The background callback, then the frame callback. */
        LdxImm(cpu, 0x94ea, 0);
        JSR_TABLE_AWAY(0x94ed, ACTOR_BACKGROUND_CALLBACK);
        LdxImm(cpu, 0x94f0, 0);
        JSR_TABLE_AWAY(0x94f3, ACTOR_FRAME_CALLBACK);
        /* Then move each actor and find its place on the screen. */
        LdxAbs(cpu, 0x94f6, ACTOR_FIRST);
        if (!Bmi(cpu, 0x94f9)) {
            for (;;) {
                StxDp(cpu, 0x94fb, SCRIPT_ACTOR);
                JSR_TABLE_AWAY(0x94fd, ACTOR_MOVE_CALLBACK);
                JSR_TABLE_AWAY(0x9500, ACTOR_PLACE_CALLBACK);
                LdxDp(cpu, 0x9503, SCRIPT_ACTOR);
                StxAbs(cpu, 0x9505, ACTOR_CURRENT);
                /* Its update callback, unless bit 15 of the bank turns it off. */
                LdaAbsX(cpu, 0x9508, ACTOR_UPDATE_BANK);
                if (!Bmi(cpu, 0x950b)) {
                    StaAbs(cpu, 0x950d, ACTOR_CALL_BANK);
                    LdaAbsX(cpu, 0x9510, ACTOR_UPDATE);
                    StaAbs(cpu, 0x9513, ACTOR_CALL);
                    JSL_AWAY(0x9516, AT(ActorCallNative));
                }
                /* A hold keeps the sprites of the balls off the screen. */
                LdxDp(cpu, 0x951a, SCRIPT_ACTOR);
                LdyAbs(cpu, 0x951c, SPRITES_HELD);
                if (!Bmi(cpu, 0x951f)) {
                    CpxImm(cpu, 0x9521, HELD_SLOTS);
                    if (!Bcs(cpu, 0x9524)) {
                        LdaAbsX(cpu, 0x9526, ACTOR_NEXT);
                        if (Bmi(cpu, 0x9529)) break;
                        Tax(cpu, 0x952b);
                        Bra(cpu, 0x952c);
                        continue;
                    }
                }
                /* Draw it if it has pictures and a pose. */
                LdaAbsX(cpu, 0x952e, ACTOR_PICTURES_BANK);
                if (!Bmi(cpu, 0x9531)) {
                    StaDp(cpu, 0x9533, SCRIPT_POINTER_BANK);
                    LdaAbsX(cpu, 0x9535, ACTOR_PICTURES);
                    StaDp(cpu, 0x9538, SCRIPT_POINTER);
                    LdaAbsX(cpu, 0x953a, ACTOR_POSE);
                    if (!Bmi(cpu, 0x953d)) {
                        JSR_TABLE_AWAY(0x953f, ACTOR_DRAW_CALLBACK);
                    }
                }
                LdxDp(cpu, 0x9542, SCRIPT_ACTOR);
                LdaAbsX(cpu, 0x9544, ACTOR_NEXT);
                Tax(cpu, 0x9547);
                if (!Bpl(cpu, 0x9548)) break;
            }
        }
    }
    return Rtl(cpu, 0x954a);
    }
}

/* $80:954B: X = actor. Run each of its threads for this frame, unless bit 14 of
 * ACTOR_UPDATE_BANK holds the scripts. */
static RecompReturn ActorThreadsRun(CpuState *cpu) {
    GUEST_RESUMABLE {
    BitAbsX(cpu, 0x954b, ACTOR_UPDATE_BANK);
    if (!Bvs(cpu, 0x954e)) {
        LdyAbsX(cpu, 0x9550, ACTOR_THREAD);
        do {
            StyDp(cpu, 0x9553, SCRIPT_THREAD);
            LdaAbsY(cpu, 0x9555, THREAD_NEXT);
            StaAbs(cpu, 0x9558, THREAD_NEXT_TO_RUN);
            JSR_AWAY(0x955b, AT(ActorThreadRun));
            LdyAbs(cpu, 0x955e, THREAD_NEXT_TO_RUN);
        } while (Bpl(cpu, 0x9561));
    }
    return Rts(cpu, 0x9563);
    }
}

/* $80:9564: SCRIPT_THREAD = thread. When its delay is over, run opcodes until one sets a
 * delay; then count the delay down. Opcodes from $70 have the delay in their low four bits. */
static RecompReturn ActorThreadRun(CpuState *cpu) {
    GUEST_RESUMABLE {
    LdxDp(cpu, 0x9564, SCRIPT_THREAD);
    LdaAbsX(cpu, 0x9566, THREAD_DELAY);
    if (!Bne(cpu, 0x9569)) {
        /* Set up the script pointer and the stack of the thread, eight words from
         * THREAD_STACKS. */
        LdyAbsX(cpu, 0x956b, THREAD_SCRIPT);
        LdaAbsX(cpu, 0x956e, THREAD_SCRIPT_BANK);
        StaDp(cpu, 0x9571, SCRIPT_BANK_HERE);
        Txa(cpu, 0x9573);
        AslA(cpu, 0x9574);
        AslA(cpu, 0x9575);
        AslA(cpu, 0x9576);
        AdcImm(cpu, 0x9577, THREAD_STACKS);
        StaDp(cpu, 0x957a, THREAD_STACK);
        do {
            /* Read an opcode; below $70 it is an entry of the long table. */
            LdaDpLongY(cpu, 0x957c, SCRIPT_BASE);
            Iny(cpu, 0x957e);
            AndImm(cpu, 0x957f, 0xff);
            CmpImm(cpu, 0x9582, FIRST_SHORT_OPCODE);
            if (!Bcs(cpu, 0x9585)) {
                AslA(cpu, 0x9587);
                Tax(cpu, 0x9588);
                JSR_TABLE_AWAY(0x9589, ACTOR_OPCODES);
                Bra(cpu, 0x958c);
            } else {
                /* From $70: bits 4-6 pick one of eight opcodes, bits 0-3 are the delay after
                 * it. */
                StaDp(cpu, 0x958e, SCRIPT_OPERAND);
                AndImm(cpu, 0x9590, 0xf);
                StaAbsX(cpu, 0x9593, THREAD_DELAY);
                LdaDp(cpu, 0x9596, SCRIPT_OPERAND);
                AndImm(cpu, 0x9598, 0x70);
                LsrA(cpu, 0x959b);
                LsrA(cpu, 0x959c);
                LsrA(cpu, 0x959d);
                Tax(cpu, 0x959e);
                JSR_TABLE_AWAY(0x959f, ACTOR_SHORT_OPCODES);
            }
            /* Go on until something sets a delay, then keep the place. */
            LdxDp(cpu, 0x95a2, SCRIPT_THREAD);
            LdaAbsX(cpu, 0x95a4, THREAD_DELAY);
        } while (Beq(cpu, 0x95a7));
        Tya(cpu, 0x95a9);
        StaAbsX(cpu, 0x95aa, THREAD_SCRIPT);
        LdaDp(cpu, 0x95ad, SCRIPT_BANK_HERE);
        StaAbsX(cpu, 0x95af, THREAD_SCRIPT_BANK);
    }
    DecAbsX(cpu, 0x95b2, THREAD_DELAY);
    return Rts(cpu, 0x95b5);
    }
}

/* $80:9640: Opcode $00: free the actor with all its threads and end the frame for them. */
static RecompReturn ActorOpEnd(CpuState *cpu) {
    LdxDp(cpu, 0x9640, SCRIPT_ACTOR);
    GUEST_CALL(JsrBody(cpu, 0x9642, ActorFree));
    LdxDp(cpu, 0x9645, SCRIPT_THREAD);
    SetAbsX(cpu, 0x9647, THREAD_DELAY, THREAD_ENDED);
    StaAbs(cpu, 0x964d, THREAD_NEXT_TO_RUN);
    return Rts(cpu, 0x9650);
}

/* $80:9651: Opcode $01, count byte: repeat the opcodes up to the matching loop end. */
static RecompReturn ActorOpLoopStart(CpuState *cpu) {
    LdaDpLongY(cpu, 0x9651, SCRIPT_BASE);
    LdxDp(cpu, 0x9653, SCRIPT_THREAD);
    return ActorLoopPush(cpu);
}

/* $80:9655: A = count, Y = place of the count in the script. Push the start of the loop and
 * its count on the stack of the thread. The rest of both loop opcodes. */
static RecompReturn ActorLoopPush(CpuState *cpu) {
    /* The stack gets the place of the loop, two bytes, and the count, one byte that is
     * written as a word. */
    StaDp(cpu, 0x9655, SCRIPT_OPERAND);
    Iny(cpu, 0x9657);
    StyDp(cpu, 0x9658, SCRIPT_KEPT_PLACE);
    Tya(cpu, 0x965a);
    LdyAbsX(cpu, 0x965b, THREAD_STACK_DEPTH);
    StaDpIndY(cpu, 0x965e, THREAD_STACK);
    Iny(cpu, 0x9660);
    Iny(cpu, 0x9661);
    LdaDp(cpu, 0x9662, SCRIPT_OPERAND);
    StaDpIndY(cpu, 0x9664, THREAD_STACK);
    Iny(cpu, 0x9666);
    Tya(cpu, 0x9667);
    StaAbsX(cpu, 0x9668, THREAD_STACK_DEPTH);
    LdyDp(cpu, 0x966b, SCRIPT_KEPT_PLACE);
    return Rts(cpu, 0x966d);
}

/* $80:966E: Opcode $24: start a loop whose count is the result word. The byte after the
 * opcode is skipped. */
static RecompReturn ActorOpLoopStartResult(CpuState *cpu) {
    LdxDp(cpu, 0x966e, SCRIPT_THREAD);
    LdaAbsX(cpu, 0x9670, THREAD_RESULT);
    Bra(cpu, 0x9673);
    return ActorLoopPush(cpu);
}

/* $80:9675: Opcode $02: count the innermost loop down; jump back to its start, or drop it
 * when the count is 0. */
static RecompReturn ActorOpLoopEnd(CpuState *cpu) {
    StyDp(cpu, 0x9675, SCRIPT_KEPT_PLACE);
    LdxDp(cpu, 0x9677, SCRIPT_THREAD);
    LdyAbsX(cpu, 0x9679, THREAD_STACK_DEPTH);
    /* Count down the byte on top of the stack. */
    Dey(cpu, 0x967c);
    Sep(cpu, 0x967d, 0x20);
    LdaDpIndY(cpu, 0x967f, THREAD_STACK);
    DecA(cpu, 0x9681);
    StaDpIndY(cpu, 0x9682, THREAD_STACK);
    Rep(cpu, 0x9684, 0x20);
    if (!Bne(cpu, 0x9686)) {
        Dey(cpu, 0x9688);
        Dey(cpu, 0x9689);
        Tya(cpu, 0x968a);
        StaAbsX(cpu, 0x968b, THREAD_STACK_DEPTH);
        LdyDp(cpu, 0x968e, SCRIPT_KEPT_PLACE);
        return Rts(cpu, 0x9690);
    }
    /* Not yet 0: go back to the start. */
    Dey(cpu, 0x9691);
    Dey(cpu, 0x9692);
    LdaDpIndY(cpu, 0x9693, THREAD_STACK);
    Tay(cpu, 0x9695);
    return Rts(cpu, 0x9696);
}

/* $80:9697: Opcode $19, address: jump in the same bank. */
static RecompReturn ActorOpJump(CpuState *cpu) {
    LdaDpLongY(cpu, 0x9697, SCRIPT_BASE);
    Tay(cpu, 0x9699);
    return Rts(cpu, 0x969a);
}

/* $80:969B: Opcode $03, address and bank: jump to a script in any bank. */
static RecompReturn ActorOpJumpLong(CpuState *cpu) {
    LdaDpLongY(cpu, 0x969b, SCRIPT_BASE);
    Tax(cpu, 0x969d);
    Iny(cpu, 0x969e);
    Iny(cpu, 0x969f);
    LdaDpLongY(cpu, 0x96a0, SCRIPT_BASE);
    StaDp(cpu, 0x96a2, SCRIPT_BANK_HERE);
    Txy(cpu, 0x96a4);
    return Rts(cpu, 0x96a5);
}

/* $80:96A6: Opcode $1A, address: call a script in the same bank. */
static RecompReturn ActorOpCall(CpuState *cpu) {
    LdaDpLongY(cpu, 0x96a6, SCRIPT_BASE);
    StaDp(cpu, 0x96a8, SCRIPT_OPERAND);
    Iny(cpu, 0x96aa);
    Iny(cpu, 0x96ab);
    Tya(cpu, 0x96ac);
    LdxDp(cpu, 0x96ad, SCRIPT_THREAD);
    LdyAbsX(cpu, 0x96af, THREAD_STACK_DEPTH);
    StaDpIndY(cpu, 0x96b2, THREAD_STACK);
    /* The return address is behind the operand. */
    Iny(cpu, 0x96b4);
    Iny(cpu, 0x96b5);
    Tya(cpu, 0x96b6);
    StaAbsX(cpu, 0x96b7, THREAD_STACK_DEPTH);
    LdyDp(cpu, 0x96ba, SCRIPT_OPERAND);
    return Rts(cpu, 0x96bc);
}

/* $80:96BD: Opcode $1B: return from a call in the same bank. With an empty stack the thread
 * ends. */
static RecompReturn ActorOpReturn(CpuState *cpu) {
    StyDp(cpu, 0x96bd, SCRIPT_KEPT_PLACE);
    LdxDp(cpu, 0x96bf, SCRIPT_THREAD);
    LdyAbsX(cpu, 0x96c1, THREAD_STACK_DEPTH);
    if (!Bne(cpu, 0x96c4)) {
        JmpAbs(cpu, 0x96c6);
        return ActorOpEndThread(cpu);
    }
    Dey(cpu, 0x96c9);
    Dey(cpu, 0x96ca);
    Tya(cpu, 0x96cb);
    StaAbsX(cpu, 0x96cc, THREAD_STACK_DEPTH);
    LdaDpIndY(cpu, 0x96cf, THREAD_STACK);
    Tay(cpu, 0x96d1);
    return Rts(cpu, 0x96d2);
}

/* $80:96D3: Opcode $04, address and bank: call a script in any bank. */
static RecompReturn ActorOpCallLong(CpuState *cpu) {
    LdaDpLongY(cpu, 0x96d3, SCRIPT_BASE);
    StaDp(cpu, 0x96d5, SCRIPT_POINTER);
    Iny(cpu, 0x96d7);
    Iny(cpu, 0x96d8);
    LdaDpLongY(cpu, 0x96d9, SCRIPT_BASE);
    StaDp(cpu, 0x96db, SCRIPT_POINTER_BANK);
    Iny(cpu, 0x96dd);
    Tya(cpu, 0x96de);
    LdxDp(cpu, 0x96df, SCRIPT_THREAD);
    LdyAbsX(cpu, 0x96e1, THREAD_STACK_DEPTH);
    StaDpIndY(cpu, 0x96e4, THREAD_STACK);
    Iny(cpu, 0x96e6);
    Iny(cpu, 0x96e7);
    LdaDp(cpu, 0x96e8, SCRIPT_BANK_HERE);
    StaDpIndY(cpu, 0x96ea, THREAD_STACK);
    Iny(cpu, 0x96ec);
    Tya(cpu, 0x96ed);
    StaAbsX(cpu, 0x96ee, THREAD_STACK_DEPTH);
    LdaDp(cpu, 0x96f1, SCRIPT_POINTER_BANK);
    StaDp(cpu, 0x96f3, SCRIPT_BANK_HERE);
    LdyDp(cpu, 0x96f5, SCRIPT_POINTER);
    return Rts(cpu, 0x96f7);
}

/* $80:96F8: Opcode $05: return from a long call. With an empty stack the thread ends. */
static RecompReturn ActorOpReturnLong(CpuState *cpu) {
    LdxDp(cpu, 0x96f8, SCRIPT_THREAD);
    LdyAbsX(cpu, 0x96fa, THREAD_STACK_DEPTH);
    if (!Bne(cpu, 0x96fd)) {
        JmpAbs(cpu, 0x96ff);
        return ActorOpEndThread(cpu);
    }
    Dey(cpu, 0x9702);
    LdaDpIndY(cpu, 0x9703, THREAD_STACK);
    StaDp(cpu, 0x9705, SCRIPT_BANK_HERE);
    Dey(cpu, 0x9707);
    Dey(cpu, 0x9708);
    Tya(cpu, 0x9709);
    StaAbsX(cpu, 0x970a, THREAD_STACK_DEPTH);
    LdaDpIndY(cpu, 0x970d, THREAD_STACK);
    Tay(cpu, 0x970f);
    return Rts(cpu, 0x9710);
}

/* $80:9711: Opcode $06, byte: sleep for that many frames. */
static RecompReturn ActorOpWait(CpuState *cpu) {
    LdxDp(cpu, 0x9711, SCRIPT_THREAD);
    LdaDpLongY(cpu, 0x9713, SCRIPT_BASE);
    AndImm(cpu, 0x9715, 0xff);
    StaAbsX(cpu, 0x9718, THREAD_DELAY);
    Iny(cpu, 0x971b);
    return Rts(cpu, 0x971c);
}

/* $80:971D: Opcode $3D, byte: set the pose, the number of the picture; $FF hides the actor. */
static RecompReturn ActorOpPose(CpuState *cpu) {
    LdxDp(cpu, 0x971d, SCRIPT_ACTOR);
    LdaDpLongY(cpu, 0x971f, SCRIPT_BASE);
    AndImm(cpu, 0x9721, 0xff);
    CmpImm(cpu, 0x9724, POSE_HIDDEN);
    if (!Bne(cpu, 0x9727)) {
        /* $FF is the word -1: hidden. */
        LdaImm(cpu, 0x9729, 0xffff);
    }
    StaAbsX(cpu, 0x972c, ACTOR_POSE);
    Iny(cpu, 0x972f);
    return Rts(cpu, 0x9730);
}

/* $80:9731: Opcode $28, word: set X, in the middle of the pixel. */
static RecompReturn ActorOpSetX(CpuState *cpu) {
    LdxDp(cpu, 0x9731, SCRIPT_ACTOR);
    LdaDpLongY(cpu, 0x9733, SCRIPT_BASE);
    Iny(cpu, 0x9735);
    Iny(cpu, 0x9736);
    StaAbsX(cpu, 0x9737, ACTOR_X);
    SetAbsX(cpu, 0x973a, ACTOR_X_FRACTION, HALF_PIXEL);
    return Rts(cpu, 0x9740);
}

/* $80:9741: Opcode $29, word: set Y, in the middle of the pixel. */
static RecompReturn ActorOpSetY(CpuState *cpu) {
    LdxDp(cpu, 0x9741, SCRIPT_ACTOR);
    LdaDpLongY(cpu, 0x9743, SCRIPT_BASE);
    Iny(cpu, 0x9745);
    Iny(cpu, 0x9746);
    StaAbsX(cpu, 0x9747, ACTOR_Y);
    SetAbsX(cpu, 0x974a, ACTOR_Y_FRACTION, HALF_PIXEL);
    return Rts(cpu, 0x9750);
}

/* $80:9751: Opcode $2A, word: set Z, in the middle of the pixel. */
static RecompReturn ActorOpSetZ(CpuState *cpu) {
    LdxDp(cpu, 0x9751, SCRIPT_ACTOR);
    LdaDpLongY(cpu, 0x9753, SCRIPT_BASE);
    Iny(cpu, 0x9755);
    Iny(cpu, 0x9756);
    StaAbsX(cpu, 0x9757, ACTOR_Z);
    SetAbsX(cpu, 0x975a, ACTOR_Z_FRACTION, HALF_PIXEL);
    return Rts(cpu, 0x9760);
}

/* $80:9761: Opcode $3B, three words: set X, Y and Z, in the middle of the pixel. */
static RecompReturn ActorOpSetPlace(CpuState *cpu) {
    LdxDp(cpu, 0x9761, SCRIPT_ACTOR);
    for (unsigned i = 0; i < 3; ++i) {
        LdaDpLongY(cpu, (uint16_t)(0x9763 + 7 * i), SCRIPT_BASE);
        Iny(cpu, (uint16_t)(0x9765 + 7 * i));
        Iny(cpu, (uint16_t)(0x9766 + 7 * i));
        StaAbsX(cpu, (uint16_t)(0x9767 + 7 * i), (uint16_t)(ACTOR_X + 32 * i));
    }
    SetAbsX(cpu, 0x9778, ACTOR_X_FRACTION, HALF_PIXEL);
    StaAbsX(cpu, 0x977e, ACTOR_Y_FRACTION);
    StaAbsX(cpu, 0x9781, ACTOR_Z_FRACTION);
    return Rts(cpu, 0x9784);
}

/* $80:9785: Opcode $41, signed 8.8 word: set the velocity along X. Pixels go to the whole
 * word, the rest to the fraction. */
static RecompReturn ActorOpVelocityX(CpuState *cpu) {
    LdxDp(cpu, 0x9785, SCRIPT_ACTOR);
    LdaDpLongY(cpu, 0x9787, SCRIPT_BASE);
    Iny(cpu, 0x9789);
    Iny(cpu, 0x978a);
    StaDp(cpu, 0x978b, SCRIPT_OPERAND);
    /* The low byte is the fraction. */
    AndImm(cpu, 0x978d, 0xff);
    Xba(cpu, 0x9790);
    StaAbsX(cpu, 0x9791, ACTOR_VELOCITY_X_FRACTION);
    LdaDp(cpu, 0x9794, SCRIPT_OPERAND);
    /* The high byte, extended with its sign, is the whole part. */
    AndImm(cpu, 0x9796, 0xff00);
    if (!Bpl(cpu, 0x9799)) OraImm(cpu, 0x979b, 0xff);
    Xba(cpu, 0x979e);
    StaAbsX(cpu, 0x979f, ACTOR_VELOCITY_X);
    return Rts(cpu, 0x97a2);
}

/* $80:97A3: Opcode $42, signed 8.8 word: set the velocity along Y. Pixels go to the whole
 * word, the rest to the fraction. */
static RecompReturn ActorOpVelocityY(CpuState *cpu) {
    LdxDp(cpu, 0x97a3, SCRIPT_ACTOR);
    LdaDpLongY(cpu, 0x97a5, SCRIPT_BASE);
    Iny(cpu, 0x97a7);
    Iny(cpu, 0x97a8);
    StaDp(cpu, 0x97a9, SCRIPT_OPERAND);
    /* The low byte is the fraction. */
    AndImm(cpu, 0x97ab, 0xff);
    Xba(cpu, 0x97ae);
    StaAbsX(cpu, 0x97af, ACTOR_VELOCITY_Y_FRACTION);
    LdaDp(cpu, 0x97b2, SCRIPT_OPERAND);
    /* The high byte, extended with its sign, is the whole part. */
    AndImm(cpu, 0x97b4, 0xff00);
    if (!Bpl(cpu, 0x97b7)) OraImm(cpu, 0x97b9, 0xff);
    Xba(cpu, 0x97bc);
    StaAbsX(cpu, 0x97bd, ACTOR_VELOCITY_Y);
    return Rts(cpu, 0x97c0);
}

/* $80:97C1: Opcode $43, signed 8.8 word: set the velocity along Z. Pixels go to the whole
 * word, the rest to the fraction. */
static RecompReturn ActorOpVelocityZ(CpuState *cpu) {
    LdxDp(cpu, 0x97c1, SCRIPT_ACTOR);
    LdaDpLongY(cpu, 0x97c3, SCRIPT_BASE);
    Iny(cpu, 0x97c5);
    Iny(cpu, 0x97c6);
    StaDp(cpu, 0x97c7, SCRIPT_OPERAND);
    /* The low byte is the fraction. */
    AndImm(cpu, 0x97c9, 0xff);
    Xba(cpu, 0x97cc);
    StaAbsX(cpu, 0x97cd, ACTOR_VELOCITY_Z_FRACTION);
    LdaDp(cpu, 0x97d0, SCRIPT_OPERAND);
    /* The high byte, extended with its sign, is the whole part. */
    AndImm(cpu, 0x97d2, 0xff00);
    if (!Bpl(cpu, 0x97d5)) OraImm(cpu, 0x97d7, 0xff);
    Xba(cpu, 0x97da);
    StaAbsX(cpu, 0x97db, ACTOR_VELOCITY_Z);
    return Rts(cpu, 0x97de);
}

/* $80:97DF: Opcode $2E, signed 8.8 word: add to the velocity along X. */
static RecompReturn ActorOpAddVelocityX(CpuState *cpu) {
    LdxDp(cpu, 0x97df, SCRIPT_ACTOR);
    LdaDpLongY(cpu, 0x97e1, SCRIPT_BASE);
    Iny(cpu, 0x97e3);
    Iny(cpu, 0x97e4);
    StaDp(cpu, 0x97e5, SCRIPT_OPERAND);
    /* The low byte is the fraction. */
    AndImm(cpu, 0x97e7, 0xff);
    Xba(cpu, 0x97ea);
    AddAbsX(cpu, 0x97eb, ACTOR_VELOCITY_X_FRACTION);
    StaAbsX(cpu, 0x97ef, ACTOR_VELOCITY_X_FRACTION);
    LdaDp(cpu, 0x97f2, SCRIPT_OPERAND);
    /* The high byte, extended with its sign, is the whole part. */
    AndImm(cpu, 0x97f4, 0xff00);
    if (!Bpl(cpu, 0x97f7)) OraImm(cpu, 0x97f9, 0xff);
    Xba(cpu, 0x97fc);
    AdcAbsX(cpu, 0x97fd, ACTOR_VELOCITY_X);
    StaAbsX(cpu, 0x9800, ACTOR_VELOCITY_X);
    return Rts(cpu, 0x9803);
}

/* $80:9804: Opcode $2F, signed 8.8 word: add to the velocity along Y. */
static RecompReturn ActorOpAddVelocityY(CpuState *cpu) {
    LdxDp(cpu, 0x9804, SCRIPT_ACTOR);
    LdaDpLongY(cpu, 0x9806, SCRIPT_BASE);
    Iny(cpu, 0x9808);
    Iny(cpu, 0x9809);
    StaDp(cpu, 0x980a, SCRIPT_OPERAND);
    /* The low byte is the fraction. */
    AndImm(cpu, 0x980c, 0xff);
    Xba(cpu, 0x980f);
    AddAbsX(cpu, 0x9810, ACTOR_VELOCITY_Y_FRACTION);
    StaAbsX(cpu, 0x9814, ACTOR_VELOCITY_Y_FRACTION);
    LdaDp(cpu, 0x9817, SCRIPT_OPERAND);
    /* The high byte, extended with its sign, is the whole part. */
    AndImm(cpu, 0x9819, 0xff00);
    if (!Bpl(cpu, 0x981c)) OraImm(cpu, 0x981e, 0xff);
    Xba(cpu, 0x9821);
    AdcAbsX(cpu, 0x9822, ACTOR_VELOCITY_Y);
    StaAbsX(cpu, 0x9825, ACTOR_VELOCITY_Y);
    return Rts(cpu, 0x9828);
}

/* $80:9829: Opcode $30, signed 8.8 word: add to the velocity along Z. */
static RecompReturn ActorOpAddVelocityZ(CpuState *cpu) {
    LdxDp(cpu, 0x9829, SCRIPT_ACTOR);
    LdaDpLongY(cpu, 0x982b, SCRIPT_BASE);
    Iny(cpu, 0x982d);
    Iny(cpu, 0x982e);
    StaDp(cpu, 0x982f, SCRIPT_OPERAND);
    /* The low byte is the fraction. */
    AndImm(cpu, 0x9831, 0xff);
    Xba(cpu, 0x9834);
    AddAbsX(cpu, 0x9835, ACTOR_VELOCITY_Z_FRACTION);
    StaAbsX(cpu, 0x9839, ACTOR_VELOCITY_Z_FRACTION);
    LdaDp(cpu, 0x983c, SCRIPT_OPERAND);
    /* The high byte, extended with its sign, is the whole part. */
    AndImm(cpu, 0x983e, 0xff00);
    if (!Bpl(cpu, 0x9841)) OraImm(cpu, 0x9843, 0xff);
    Xba(cpu, 0x9846);
    AdcAbsX(cpu, 0x9847, ACTOR_VELOCITY_Z);
    StaAbsX(cpu, 0x984a, ACTOR_VELOCITY_Z);
    return Rts(cpu, 0x984d);
}

/* $80:984E: Opcode $31, background (0-3) and word: set X of a background of the engine. */
static RecompReturn ActorOpBackgroundX(CpuState *cpu) {
    LdaDpLongY(cpu, 0x984e, SCRIPT_BASE);
    AndImm(cpu, 0x9850, 0xff);
    AslA(cpu, 0x9853);
    Tax(cpu, 0x9854);
    Iny(cpu, 0x9855);
    LdaDpLongY(cpu, 0x9856, SCRIPT_BASE);
    StaAbsX(cpu, 0x9858, ACTOR_BACKGROUND_X);
    StzAbsX(cpu, 0x985b, ACTOR_BACKGROUND_X_FRACTION);
    Iny(cpu, 0x985e);
    Iny(cpu, 0x985f);
    return Rts(cpu, 0x9860);
}

/* $80:9861: Opcode $32, background (0-3) and word: set Y of a background of the engine. */
static RecompReturn ActorOpBackgroundY(CpuState *cpu) {
    LdaDpLongY(cpu, 0x9861, SCRIPT_BASE);
    AndImm(cpu, 0x9863, 0xff);
    AslA(cpu, 0x9866);
    Tax(cpu, 0x9867);
    Iny(cpu, 0x9868);
    LdaDpLongY(cpu, 0x9869, SCRIPT_BASE);
    StaAbsX(cpu, 0x986b, ACTOR_BACKGROUND_Y);
    StzAbsX(cpu, 0x986e, ACTOR_BACKGROUND_Y_FRACTION);
    Iny(cpu, 0x9871);
    Iny(cpu, 0x9872);
    return Rts(cpu, 0x9873);
}

/* $80:9874: Opcode $33, background (0-3) and signed 8.8 word: set the velocity of a
 * background along X. */
static RecompReturn ActorOpBackgroundVelocityX(CpuState *cpu) {
    LdaDpLongY(cpu, 0x9874, SCRIPT_BASE);
    AndImm(cpu, 0x9876, 0xff);
    AslA(cpu, 0x9879);
    Tax(cpu, 0x987a);
    Iny(cpu, 0x987b);
    LdaDpLongY(cpu, 0x987c, SCRIPT_BASE);
    StaDp(cpu, 0x987e, SCRIPT_OPERAND);
    /* The low byte is the fraction. */
    AndImm(cpu, 0x9880, 0xff);
    Xba(cpu, 0x9883);
    StaAbsX(cpu, 0x9884, ACTOR_BACKGROUND_VELOCITY_X_FRACTION);
    LdaDp(cpu, 0x9887, SCRIPT_OPERAND);
    /* The high byte, extended with its sign, is the whole part. */
    AndImm(cpu, 0x9889, 0xff00);
    if (!Bpl(cpu, 0x988c)) OraImm(cpu, 0x988e, 0xff);
    Xba(cpu, 0x9891);
    StaAbsX(cpu, 0x9892, ACTOR_BACKGROUND_VELOCITY_X);
    Iny(cpu, 0x9895);
    Iny(cpu, 0x9896);
    return Rts(cpu, 0x9897);
}

/* $80:9898: Opcode $34, background (0-3) and signed 8.8 word: set the velocity of a
 * background along Y. */
static RecompReturn ActorOpBackgroundVelocityY(CpuState *cpu) {
    LdaDpLongY(cpu, 0x9898, SCRIPT_BASE);
    AndImm(cpu, 0x989a, 0xff);
    AslA(cpu, 0x989d);
    Tax(cpu, 0x989e);
    Iny(cpu, 0x989f);
    LdaDpLongY(cpu, 0x98a0, SCRIPT_BASE);
    StaDp(cpu, 0x98a2, SCRIPT_OPERAND);
    /* The low byte is the fraction. */
    AndImm(cpu, 0x98a4, 0xff);
    Xba(cpu, 0x98a7);
    StaAbsX(cpu, 0x98a8, ACTOR_BACKGROUND_VELOCITY_Y_FRACTION);
    LdaDp(cpu, 0x98ab, SCRIPT_OPERAND);
    /* The high byte, extended with its sign, is the whole part. */
    AndImm(cpu, 0x98ad, 0xff00);
    if (!Bpl(cpu, 0x98b0)) OraImm(cpu, 0x98b2, 0xff);
    Xba(cpu, 0x98b5);
    StaAbsX(cpu, 0x98b6, ACTOR_BACKGROUND_VELOCITY_Y);
    Iny(cpu, 0x98b9);
    Iny(cpu, 0x98ba);
    return Rts(cpu, 0x98bb);
}

/* $80:98BC: Opcode $35, background (0-3) and signed 8.8 word: add to the velocity of a
 * background along X. */
static RecompReturn ActorOpBackgroundAddVelocityX(CpuState *cpu) {
    LdaDpLongY(cpu, 0x98bc, SCRIPT_BASE);
    AndImm(cpu, 0x98be, 0xff);
    AslA(cpu, 0x98c1);
    Tax(cpu, 0x98c2);
    Iny(cpu, 0x98c3);
    LdaDpLongY(cpu, 0x98c4, SCRIPT_BASE);
    StaDp(cpu, 0x98c6, SCRIPT_OPERAND);
    /* The low byte is the fraction. */
    AndImm(cpu, 0x98c8, 0xff);
    Xba(cpu, 0x98cb);
    AddAbsX(cpu, 0x98cc, ACTOR_BACKGROUND_VELOCITY_X_FRACTION);
    StaAbsX(cpu, 0x98d0, ACTOR_BACKGROUND_VELOCITY_X_FRACTION);
    LdaDp(cpu, 0x98d3, SCRIPT_OPERAND);
    /* The high byte, extended with its sign, is the whole part. */
    AndImm(cpu, 0x98d5, 0xff00);
    if (!Bpl(cpu, 0x98d8)) OraImm(cpu, 0x98da, 0xff);
    Xba(cpu, 0x98dd);
    AdcAbsX(cpu, 0x98de, ACTOR_BACKGROUND_VELOCITY_X);
    StaAbsX(cpu, 0x98e1, ACTOR_BACKGROUND_VELOCITY_X);
    Iny(cpu, 0x98e4);
    Iny(cpu, 0x98e5);
    return Rts(cpu, 0x98e6);
}

/* $80:98E7: Opcode $36, background (0-3) and signed 8.8 word: add to the velocity of a
 * background along Y. */
static RecompReturn ActorOpBackgroundAddVelocityY(CpuState *cpu) {
    LdaDpLongY(cpu, 0x98e7, SCRIPT_BASE);
    AndImm(cpu, 0x98e9, 0xff);
    AslA(cpu, 0x98ec);
    Tax(cpu, 0x98ed);
    Iny(cpu, 0x98ee);
    LdaDpLongY(cpu, 0x98ef, SCRIPT_BASE);
    StaDp(cpu, 0x98f1, SCRIPT_OPERAND);
    /* The low byte is the fraction. */
    AndImm(cpu, 0x98f3, 0xff);
    Xba(cpu, 0x98f6);
    AddAbsX(cpu, 0x98f7, ACTOR_BACKGROUND_VELOCITY_Y_FRACTION);
    StaAbsX(cpu, 0x98fb, ACTOR_BACKGROUND_VELOCITY_Y_FRACTION);
    LdaDp(cpu, 0x98fe, SCRIPT_OPERAND);
    /* The high byte, extended with its sign, is the whole part. */
    AndImm(cpu, 0x9900, 0xff00);
    if (!Bpl(cpu, 0x9903)) OraImm(cpu, 0x9905, 0xff);
    Xba(cpu, 0x9908);
    AdcAbsX(cpu, 0x9909, ACTOR_BACKGROUND_VELOCITY_Y);
    StaAbsX(cpu, 0x990c, ACTOR_BACKGROUND_VELOCITY_Y);
    Iny(cpu, 0x990f);
    Iny(cpu, 0x9910);
    return Rts(cpu, 0x9911);
}

/* $80:9912: Opcode $2B, word: add to X. */
static RecompReturn ActorOpAddX(CpuState *cpu) {
    LdxDp(cpu, 0x9912, SCRIPT_ACTOR);
    LdaDpLongY(cpu, 0x9914, SCRIPT_BASE);
    AddAbsX(cpu, 0x9916, ACTOR_X);
    StaAbsX(cpu, 0x991a, ACTOR_X);
    Iny(cpu, 0x991d);
    Iny(cpu, 0x991e);
    return Rts(cpu, 0x991f);
}

/* $80:9920: Opcode $2C, word: add to Y. */
static RecompReturn ActorOpAddY(CpuState *cpu) {
    LdxDp(cpu, 0x9920, SCRIPT_ACTOR);
    LdaDpLongY(cpu, 0x9922, SCRIPT_BASE);
    AddAbsX(cpu, 0x9924, ACTOR_Y);
    StaAbsX(cpu, 0x9928, ACTOR_Y);
    Iny(cpu, 0x992b);
    Iny(cpu, 0x992c);
    return Rts(cpu, 0x992d);
}

/* $80:992E: Opcode $2D, word: add to Z. */
static RecompReturn ActorOpAddZ(CpuState *cpu) {
    LdxDp(cpu, 0x992e, SCRIPT_ACTOR);
    LdaDpLongY(cpu, 0x9930, SCRIPT_BASE);
    AddAbsX(cpu, 0x9932, ACTOR_Z);
    StaAbsX(cpu, 0x9936, ACTOR_Z);
    Iny(cpu, 0x9939);
    Iny(cpu, 0x993a);
    return Rts(cpu, 0x993b);
}

/* $80:993C: Opcode $37, background (0-3) and word: add to X of a background. */
static RecompReturn ActorOpBackgroundAddX(CpuState *cpu) {
    LdaDpLongY(cpu, 0x993c, SCRIPT_BASE);
    AndImm(cpu, 0x993e, 0xff);
    AslA(cpu, 0x9941);
    Tax(cpu, 0x9942);
    Iny(cpu, 0x9943);
    LdaDpLongY(cpu, 0x9944, SCRIPT_BASE);
    AddAbsX(cpu, 0x9946, ACTOR_BACKGROUND_X);
    StaAbsX(cpu, 0x994a, ACTOR_BACKGROUND_X);
    Iny(cpu, 0x994d);
    Iny(cpu, 0x994e);
    return Rts(cpu, 0x994f);
}

/* $80:9950: Opcode $38, background (0-3) and word: add to Y of a background. */
static RecompReturn ActorOpBackgroundAddY(CpuState *cpu) {
    LdaDpLongY(cpu, 0x9950, SCRIPT_BASE);
    AndImm(cpu, 0x9952, 0xff);
    AslA(cpu, 0x9955);
    Tax(cpu, 0x9956);
    Iny(cpu, 0x9957);
    LdaDpLongY(cpu, 0x9958, SCRIPT_BASE);
    AddAbsX(cpu, 0x995a, ACTOR_BACKGROUND_Y);
    StaAbsX(cpu, 0x995e, ACTOR_BACKGROUND_Y);
    Iny(cpu, 0x9961);
    Iny(cpu, 0x9962);
    return Rts(cpu, 0x9963);
}

/* $80:9964: Opcode $39: set all three velocities to zero. */
static RecompReturn ActorOpStop(CpuState *cpu) {
    LdxDp(cpu, 0x9964, SCRIPT_ACTOR);
    for (unsigned i = 0; i < 3; ++i) {
        StzAbsX(cpu, (uint16_t)(0x9966 + 6 * i), (uint16_t)(ACTOR_VELOCITY_X_FRACTION + 32 * i));
        StzAbsX(cpu, (uint16_t)(0x9969 + 6 * i), (uint16_t)(ACTOR_VELOCITY_X + 32 * i));
    }
    return Rts(cpu, 0x9978);
}

/* $80:9979: Opcode $3A, background (0-3): set both of its velocities to zero. */
static RecompReturn ActorOpBackgroundStop(CpuState *cpu) {
    LdaDpLongY(cpu, 0x9979, SCRIPT_BASE);
    AndImm(cpu, 0x997b, 0xff);
    AslA(cpu, 0x997e);
    Tax(cpu, 0x997f);
    StzAbsX(cpu, 0x9980, ACTOR_BACKGROUND_VELOCITY_X_FRACTION);
    StzAbsX(cpu, 0x9983, ACTOR_BACKGROUND_VELOCITY_X);
    StzAbsX(cpu, 0x9986, ACTOR_BACKGROUND_VELOCITY_Y_FRACTION);
    StzAbsX(cpu, 0x9989, ACTOR_BACKGROUND_VELOCITY_Y);
    Iny(cpu, 0x998c);
    return Rts(cpu, 0x998d);
}

/* $80:998E: Opcode $3C, byte: set the sprite bucket, the drawing order. */
static RecompReturn ActorOpBucket(CpuState *cpu) {
    LdxDp(cpu, 0x998e, SCRIPT_ACTOR);
    LdaDpLongY(cpu, 0x9990, SCRIPT_BASE);
    Iny(cpu, 0x9992);
    AndImm(cpu, 0x9993, 0xff);
    StaAbsX(cpu, 0x9996, BALL_BUCKET);
    return Rts(cpu, 0x9999);
}

/* $80:999A: Opcode $44, long address: call machine code with A = the result word; what it
 * returns in A becomes the result word. */
static RecompReturn ActorOpNative(CpuState *cpu) {
    GUEST_RESUMABLE {
    LdaDpLongY(cpu, 0x999a, SCRIPT_BASE);
    StaAbs(cpu, 0x999c, ACTOR_CALL);
    Iny(cpu, 0x999f);
    Iny(cpu, 0x99a0);
    LdaDpLongY(cpu, 0x99a1, SCRIPT_BASE);
    Iny(cpu, 0x99a3);
    StaAbs(cpu, 0x99a4, ACTOR_CALL_BANK);
    StyDp(cpu, 0x99a7, SCRIPT_KEPT_PLACE);
    LdxDp(cpu, 0x99a9, SCRIPT_THREAD);
    LdaAbsX(cpu, 0x99ab, THREAD_RESULT);
    JSL_AWAY(0x99ae, AT(ActorCallNative));
    LdxDp(cpu, 0x99b2, SCRIPT_THREAD);
    StaAbsX(cpu, 0x99b4, THREAD_RESULT);
    LdyDp(cpu, 0x99b7, SCRIPT_KEPT_PLACE);
    return Rts(cpu, 0x99b9);
    }
}

/* $80:99BA: Opcode $0A, address: jump in the same bank if the result word is 0. */
static RecompReturn ActorOpJumpIfZero(CpuState *cpu) {
    LdxDp(cpu, 0x99ba, SCRIPT_THREAD);
    LdaAbsX(cpu, 0x99bc, THREAD_RESULT);
    if (!Bne(cpu, 0x99bf)) {
        LdaDpLongY(cpu, 0x99c1, SCRIPT_BASE);
        Tay(cpu, 0x99c3);
        return Rts(cpu, 0x99c4);
    }
    Iny(cpu, 0x99c5);
    Iny(cpu, 0x99c6);
    return Rts(cpu, 0x99c7);
}

/* $80:99C8: Opcode $0B, address: jump in the same bank if the result word is not 0. */
static RecompReturn ActorOpJumpIfNot(CpuState *cpu) {
    LdxDp(cpu, 0x99c8, SCRIPT_THREAD);
    LdaAbsX(cpu, 0x99ca, THREAD_RESULT);
    if (!Beq(cpu, 0x99cd)) {
        LdaDpLongY(cpu, 0x99cf, SCRIPT_BASE);
        Tay(cpu, 0x99d1);
        return Rts(cpu, 0x99d2);
    }
    Iny(cpu, 0x99d3);
    Iny(cpu, 0x99d4);
    return Rts(cpu, 0x99d5);
}

/* $80:99D6: Opcode $10, number of entries and addresses: jump to the entry that the result
 * word selects. With a larger result, go on after the table. */
static RecompReturn ActorOpJumpTable(CpuState *cpu) {
    LdxDp(cpu, 0x99d6, SCRIPT_THREAD);
    LdaAbsX(cpu, 0x99d8, THREAD_RESULT);
    StaDp(cpu, 0x99db, SCRIPT_OPERAND);
    LdaDpLongY(cpu, 0x99dd, SCRIPT_BASE);
    AndImm(cpu, 0x99df, 0xff);
    Iny(cpu, 0x99e2);
    StyDp(cpu, 0x99e3, SCRIPT_KEPT_PLACE);
    CmpDp(cpu, 0x99e5, SCRIPT_OPERAND);
    if (!Bcc(cpu, 0x99e7)) {
        if (Bne(cpu, 0x99e9)) return ActorTableJump(cpu);
    }
    /* Not in the table: skip its entries. */
    AslA(cpu, 0x99eb);
    AdcDp(cpu, 0x99ec, SCRIPT_KEPT_PLACE);
    Tay(cpu, 0x99ee);
    return Rts(cpu, 0x99ef);
}

/* $80:99F0: SCRIPT_OPERAND = entry, SCRIPT_KEPT_PLACE = start of a table of addresses.
 * Return Y = the address. The rest of the table jump and call. */
static RecompReturn ActorTableJump(CpuState *cpu) {
    LdaDp(cpu, 0x99f0, SCRIPT_OPERAND);
    AslA(cpu, 0x99f2);
    AddDp(cpu, 0x99f3, SCRIPT_KEPT_PLACE);
    Tay(cpu, 0x99f6);
    LdaDpLongY(cpu, 0x99f7, SCRIPT_BASE);
    Tay(cpu, 0x99f9);
    return Rts(cpu, 0x99fa);
}

/* $80:99FB: Opcode $11, number of entries and addresses: call the entry that the result word
 * selects, and return to the end of the table. With a larger result, go on after the table. */
static RecompReturn ActorOpCallTable(CpuState *cpu) {
    LdxDp(cpu, 0x99fb, SCRIPT_THREAD);
    LdaAbsX(cpu, 0x99fd, THREAD_RESULT);
    StaDp(cpu, 0x9a00, SCRIPT_OPERAND);
    LdaDpLongY(cpu, 0x9a02, SCRIPT_BASE);
    AndImm(cpu, 0x9a04, 0xff);
    Iny(cpu, 0x9a07);
    StyDp(cpu, 0x9a08, SCRIPT_KEPT_PLACE);
    CmpDp(cpu, 0x9a0a, SCRIPT_OPERAND);
    if (Bcc(cpu, 0x9a0c)) {
        AslA(cpu, 0x99eb);
        AdcDp(cpu, 0x99ec, SCRIPT_KEPT_PLACE);
        Tay(cpu, 0x99ee);
        return Rts(cpu, 0x99ef);
    }
    if (Beq(cpu, 0x9a0e)) {
        AslA(cpu, 0x99eb);
        AdcDp(cpu, 0x99ec, SCRIPT_KEPT_PLACE);
        Tay(cpu, 0x99ee);
        return Rts(cpu, 0x99ef);
    }
    /* The end of the table is the return address. */
    LdyAbsX(cpu, 0x9a10, THREAD_STACK_DEPTH);
    AslA(cpu, 0x9a13);
    AdcDp(cpu, 0x9a14, SCRIPT_KEPT_PLACE);
    StaDpIndY(cpu, 0x9a16, THREAD_STACK);
    Iny(cpu, 0x9a18);
    Iny(cpu, 0x9a19);
    Tya(cpu, 0x9a1a);
    StaAbsX(cpu, 0x9a1b, THREAD_STACK_DEPTH);
    Bra(cpu, 0x9a1e);
    return ActorTableJump(cpu);
}

/* $80:9A20: Opcode $0C: end this thread, and the actor with its last one. */
static RecompReturn ActorOpEndThread(CpuState *cpu) {
    StyDp(cpu, 0x9a20, SCRIPT_KEPT_PLACE);
    LdyDp(cpu, 0x9a22, SCRIPT_THREAD);
    return ActorThreadEnd(cpu);
}

/* $80:9A24: Y = a thread of the actor. Free it; the actor ends when it has no thread left.
 * Ends this thread, or the one after it for opcode $13. */
static RecompReturn ActorThreadEnd(CpuState *cpu) {
    LdxDp(cpu, 0x9a24, SCRIPT_ACTOR);
    GUEST_CALL(JsrBody(cpu, 0x9a26, ActorThreadFree));
    SetAbsY(cpu, 0x9a29, THREAD_DELAY, THREAD_ENDED);
    LdaAbsX(cpu, 0x9a2f, ACTOR_THREAD);
    if (!Bpl(cpu, 0x9a32)) {
        JmpAbs(cpu, 0x9a34);
        return ActorOpEnd(cpu);
    }
    LdyDp(cpu, 0x9a37, SCRIPT_KEPT_PLACE);
    return Rts(cpu, 0x9a39);
}

/* $80:9A3A: Opcode $07, address: start another thread at a script in the same bank. It runs
 * next, in this frame. Does nothing when no thread is free. */
static RecompReturn ActorOpStartThread(CpuState *cpu) {
    StyDp(cpu, 0x9a3a, SCRIPT_KEPT_PLACE);
    GUEST_CALL(JsrBody(cpu, 0x9a3c, ActorThreadTake));
    if (!Bcs(cpu, 0x9a3f)) {
        /* Put the new thread behind this one, so that it runs next. */
        StyAbs(cpu, 0x9a41, THREAD_NEXT_TO_RUN);
        LdxDp(cpu, 0x9a44, SCRIPT_THREAD);
        LdaAbsX(cpu, 0x9a46, THREAD_NEXT);
        StaAbsY(cpu, 0x9a49, THREAD_NEXT);
        Tya(cpu, 0x9a4c);
        StaAbsX(cpu, 0x9a4d, THREAD_NEXT);
        /* An empty stack, no delay, and the script in the bank of this one. */
        Tyx(cpu, 0x9a50);
        StzAbsX(cpu, 0x9a51, THREAD_STACK_DEPTH);
        StzAbsX(cpu, 0x9a54, THREAD_DELAY);
        LdyDp(cpu, 0x9a57, SCRIPT_KEPT_PLACE);
        LdaDpLongY(cpu, 0x9a59, SCRIPT_BASE);
        StaAbsX(cpu, 0x9a5b, THREAD_SCRIPT);
        LdaDp(cpu, 0x9a5e, SCRIPT_BANK_HERE);
        StaAbsX(cpu, 0x9a60, THREAD_SCRIPT_BANK);
        Iny(cpu, 0x9a63);
        Iny(cpu, 0x9a64);
        return Rts(cpu, 0x9a65);
    }
    LdyDp(cpu, 0x9a66, SCRIPT_KEPT_PLACE);
    Iny(cpu, 0x9a68);
    Iny(cpu, 0x9a69);
    return Rts(cpu, 0x9a6a);
}

/* $80:9A6B: Opcode $13: end the thread after this one in the list of the actor, which is the
 * one it started last. */
static RecompReturn ActorOpEndNextThread(CpuState *cpu) {
    StyDp(cpu, 0x9a6b, SCRIPT_KEPT_PLACE);
    LdxDp(cpu, 0x9a6d, SCRIPT_THREAD);
    LdyAbsX(cpu, 0x9a6f, THREAD_NEXT);
    Bra(cpu, 0x9a72);
    return ActorThreadEnd(cpu);
}

/* $80:9A74: Opcode $08, long address: call that routine every frame after the actor has
 * moved. Bit 7 of the bank turns the call off. */
static RecompReturn ActorOpUpdate(CpuState *cpu) {
    LdxDp(cpu, 0x9a74, SCRIPT_ACTOR);
    LdaDpLongY(cpu, 0x9a76, SCRIPT_BASE);
    StaAbsX(cpu, 0x9a78, ACTOR_UPDATE);
    Iny(cpu, 0x9a7b);
    Iny(cpu, 0x9a7c);
    Sep(cpu, 0x9a7d, 0x20);
    LdaDpLongY(cpu, 0x9a7f, SCRIPT_BASE);
    StaAbsX(cpu, 0x9a81, ACTOR_UPDATE_BANK);
    Rep(cpu, 0x9a84, 0x20);
    Iny(cpu, 0x9a86);
    return Rts(cpu, 0x9a87);
}

/* $80:9A88: Opcode $09: stay on this opcode for good, without ending the thread. */
static RecompReturn ActorOpHalt(CpuState *cpu) {
    Dey(cpu, 0x9a88);
    LdxDp(cpu, 0x9a89, SCRIPT_THREAD);
    SetAbsX(cpu, 0x9a8b, THREAD_DELAY, THREAD_ENDED);
    return Rts(cpu, 0x9a91);
}

/* $80:9A92: Opcode $3E: go to the next pose. */
static RecompReturn ActorOpPoseNext(CpuState *cpu) {
    LdxDp(cpu, 0x9a92, SCRIPT_ACTOR);
    IncAbsX(cpu, 0x9a94, ACTOR_POSE);
    return Rts(cpu, 0x9a97);
}

/* $80:9A98: Opcode $3F: go to the previous pose. */
static RecompReturn ActorOpPosePrevious(CpuState *cpu) {
    LdxDp(cpu, 0x9a98, SCRIPT_ACTOR);
    DecAbsX(cpu, 0x9a9a, ACTOR_POSE);
    return Rts(cpu, 0x9a9d);
}

/* $80:9A9E: Opcode $40, signed byte: add to the pose. */
static RecompReturn ActorOpPoseAdd(CpuState *cpu) {
    LdxDp(cpu, 0x9a9e, SCRIPT_ACTOR);
    LdaDpLongY(cpu, 0x9aa0, SCRIPT_BASE);
    AndImm(cpu, 0x9aa2, 0xff);
    CmpImm(cpu, 0x9aa5, 0x80);
    if (!Bcc(cpu, 0x9aa8)) {
        OraImm(cpu, 0x9aaa, 0xff00);
        Clc(cpu, 0x9aad);
    }
    AdcAbsX(cpu, 0x9aae, ACTOR_POSE);
    StaAbsX(cpu, 0x9ab1, ACTOR_POSE);
    Iny(cpu, 0x9ab4);
    return Rts(cpu, 0x9ab5);
}

/* $80:9AB6: Opcode $18, address, operator and byte: change a byte in memory. Operators: 0
 * and, 1 or, 2 add, 3 exclusive or. */
static RecompReturn ActorOpChangeByte(CpuState *cpu) {
    GUEST_RESUMABLE {
    LdaDpLongY(cpu, 0x9ab6, SCRIPT_BASE);
    StaDp(cpu, 0x9ab8, SCRIPT_POINTER);
    Iny(cpu, 0x9aba);
    Iny(cpu, 0x9abb);
    LdaDpLongY(cpu, 0x9abc, SCRIPT_BASE);
    AndImm(cpu, 0x9abe, 0xff);
    AslA(cpu, 0x9ac1);
    Tax(cpu, 0x9ac2);
    Iny(cpu, 0x9ac3);
    LdaDpLongY(cpu, 0x9ac4, SCRIPT_BASE);
    StaDp(cpu, 0x9ac6, SCRIPT_OPERAND);
    Iny(cpu, 0x9ac8);
    LdaAbsX(cpu, 0x9ac9, (uint16_t)ACTOR_OPERATORS);
    StaAbs(cpu, 0x9acc, ACTOR_CALL);
    /* The operators are written for words; with 8-bit A they change a byte. */
    LdxImm(cpu, 0x9acf, 0);
    Sep(cpu, 0x9ad2, 0x20);
    JSR_TABLE_AWAY(0x9ad4, ACTOR_CALL);
    Rep(cpu, 0x9ad7, 0x20);
    return Rts(cpu, 0x9ad9);
    }
}

/* $80:9ADA: Opcode $14, variable (0-3), operator and word: change a variable of the actor. */
static RecompReturn ActorOpChangeVariable(CpuState *cpu) {
    LdaDpLongY(cpu, 0x9ada, SCRIPT_BASE);
    AndImm(cpu, 0x9adc, 0xff);
    LdaWordTable(cpu, 0x9adf, ACTOR_VARIABLES);
    AddDp(cpu, 0x9ae5, SCRIPT_ACTOR);
    Bra(cpu, 0x9ae8);
    return ActorWordChange(cpu);
}

/* $80:9AEA: Opcode $27, operator and word: change the result word. */
static RecompReturn ActorOpChangeResult(CpuState *cpu) {
    LdaImm(cpu, 0x9aea, 0xd7e);
    AddDp(cpu, 0x9aed, SCRIPT_THREAD);
    Bra(cpu, 0x9af0);
    return ActorWordChange(cpu);
}

/* $80:9AF2: Opcode $0D, address, operator and word: change a word in memory. */
static RecompReturn ActorOpChangeWord(CpuState *cpu) {
    LdaDpLongY(cpu, 0x9af2, SCRIPT_BASE);
    Iny(cpu, 0x9af4);
    return ActorWordChange(cpu);
}

/* $80:9AF5: A = address of a word, Y = one byte before the operator. Read the operator and
 * the operand and go to the operator. The rest of three opcodes. */
static RecompReturn ActorWordChange(CpuState *cpu) {
    StaDp(cpu, 0x9af5, SCRIPT_POINTER);
    Iny(cpu, 0x9af7);
    LdaDpLongY(cpu, 0x9af8, SCRIPT_BASE);
    AndImm(cpu, 0x9afa, 0xff);
    AslA(cpu, 0x9afd);
    Tax(cpu, 0x9afe);
    Iny(cpu, 0x9aff);
    LdaDpLongY(cpu, 0x9b00, SCRIPT_BASE);
    StaDp(cpu, 0x9b02, SCRIPT_OPERAND);
    Iny(cpu, 0x9b04);
    Iny(cpu, 0x9b05);
    LdaLongX(cpu, 0x9b06, ACTOR_OPERATORS);
    StaAbs(cpu, 0x9b0a, ACTOR_CALL);
    return JmpAway(cpu, 0x9b0d, ACTOR_CALL);
}

/* $80:9B35: Opcode $0E, variable (0-3) and word: set a variable of the actor. */
static RecompReturn ActorOpSetVariable(CpuState *cpu) {
    LdaDpLongY(cpu, 0x9b35, SCRIPT_BASE);
    AndImm(cpu, 0x9b37, 0xff);
    LdaWordTable(cpu, 0x9b3a, ACTOR_VARIABLES);
    AdcDp(cpu, 0x9b40, SCRIPT_ACTOR);
    Tax(cpu, 0x9b42);
    Iny(cpu, 0x9b43);
    LdaDpLongY(cpu, 0x9b44, SCRIPT_BASE);
    StaAbsX(cpu, 0x9b46, 0x00);
    Iny(cpu, 0x9b49);
    Iny(cpu, 0x9b4a);
    return Rts(cpu, 0x9b4b);
}

/* $80:9B54: Opcode $0F: remove the update callback of the actor. */
static RecompReturn ActorOpUpdateNone(CpuState *cpu) {
    LdxDp(cpu, 0x9b54, SCRIPT_ACTOR);
    GUEST_CALL(JsrBody(cpu, 0x9b56, ActorUpdateClear));
    return Rts(cpu, 0x9b59);
}

/* $80:9B5A: Opcode $12, address and byte: write a byte to memory. */
static RecompReturn ActorOpStoreByte(CpuState *cpu) {
    LdaDpLongY(cpu, 0x9b5a, SCRIPT_BASE);
    Tax(cpu, 0x9b5c);
    Iny(cpu, 0x9b5d);
    Iny(cpu, 0x9b5e);
    Sep(cpu, 0x9b5f, 0x20);
    LdaDpLongY(cpu, 0x9b61, SCRIPT_BASE);
    StaAbsX(cpu, 0x9b63, 0x00);
    Rep(cpu, 0x9b66, 0x20);
    Iny(cpu, 0x9b68);
    return Rts(cpu, 0x9b69);
}

/* $80:9B6A: Opcode $15, address and word: write a word to memory. */
static RecompReturn ActorOpStoreWord(CpuState *cpu) {
    LdaDpLongY(cpu, 0x9b6a, SCRIPT_BASE);
    Tax(cpu, 0x9b6c);
    Iny(cpu, 0x9b6d);
    Iny(cpu, 0x9b6e);
    LdaDpLongY(cpu, 0x9b6f, SCRIPT_BASE);
    StaAbsX(cpu, 0x9b71, 0x00);
    Iny(cpu, 0x9b74);
    Iny(cpu, 0x9b75);
    return Rts(cpu, 0x9b76);
}

/* $80:9B77: Opcode $16, address: if the result word is 0, leave the innermost loop and jump.
 * Otherwise go on. */
static RecompReturn ActorOpLeaveIfZero(CpuState *cpu) {
    LdxDp(cpu, 0x9b77, SCRIPT_THREAD);
    LdaAbsX(cpu, 0x9b79, THREAD_RESULT);
    if (Bne(cpu, 0x9b7c)) {
        Iny(cpu, 0x9b8c);
        Iny(cpu, 0x9b8d);
        return Rts(cpu, 0x9b8e);
    }
    return ActorLoopLeave(cpu);
}

/* $80:9B7E: X = thread, Y = place of an address. Drop the innermost loop from the stack and
 * jump. The rest of the two conditional opcodes. */
static RecompReturn ActorLoopLeave(CpuState *cpu) {
    LdaDpLongY(cpu, 0x9b7e, SCRIPT_BASE);
    Tay(cpu, 0x9b80);
    LdaAbsX(cpu, 0x9b81, THREAD_STACK_DEPTH);
    SubImm(cpu, 0x9b84, 3);
    StaAbsX(cpu, 0x9b88, THREAD_STACK_DEPTH);
    return Rts(cpu, 0x9b8b);
}

/* $80:9B8F: Opcode $17, address: if the result word is not 0, leave the innermost loop and
 * jump. Otherwise go on. */
static RecompReturn ActorOpLeaveIfNot(CpuState *cpu) {
    LdxDp(cpu, 0x9b8f, SCRIPT_THREAD);
    LdaAbsX(cpu, 0x9b91, THREAD_RESULT);
    if (Beq(cpu, 0x9b94)) {
        Iny(cpu, 0x9b8c);
        Iny(cpu, 0x9b8d);
        return Rts(cpu, 0x9b8e);
    }
    Bra(cpu, 0x9b96);
    return ActorLoopLeave(cpu);
}

/* $80:9B98: Opcode $1C, long address: set the table of pictures that the poses number. */
static RecompReturn ActorOpPictures(CpuState *cpu) {
    LdxDp(cpu, 0x9b98, SCRIPT_ACTOR);
    LdaDpLongY(cpu, 0x9b9a, SCRIPT_BASE);
    StaAbsX(cpu, 0x9b9c, ACTOR_PICTURES);
    Iny(cpu, 0x9b9f);
    Iny(cpu, 0x9ba0);
    Sep(cpu, 0x9ba1, 0x20);
    LdaDpLongY(cpu, 0x9ba3, SCRIPT_BASE);
    StaAbsX(cpu, 0x9ba5, ACTOR_PICTURES_BANK);
    Rep(cpu, 0x9ba8, 0x20);
    Iny(cpu, 0x9baa);
    return Rts(cpu, 0x9bab);
}

/* $80:9BAC: Opcode $1D, word: set the result word. */
static RecompReturn ActorOpResult(CpuState *cpu) {
    LdaDpLongY(cpu, 0x9bac, SCRIPT_BASE);
    LdxDp(cpu, 0x9bae, SCRIPT_THREAD);
    StaAbsX(cpu, 0x9bb0, THREAD_RESULT);
    Iny(cpu, 0x9bb3);
    Iny(cpu, 0x9bb4);
    return Rts(cpu, 0x9bb5);
}

/* $80:9BB6: Opcode $1E, address: read a word in memory into the result word. */
static RecompReturn ActorOpResultLoad(CpuState *cpu) {
    LdaDpLongY(cpu, 0x9bb6, SCRIPT_BASE);
    Tax(cpu, 0x9bb8);
    LdaAbsX(cpu, 0x9bb9, 0x00);
    LdxDp(cpu, 0x9bbc, SCRIPT_THREAD);
    StaAbsX(cpu, 0x9bbe, THREAD_RESULT);
    Iny(cpu, 0x9bc1);
    Iny(cpu, 0x9bc2);
    return Rts(cpu, 0x9bc3);
}

/* $80:9BC4: Opcode $1F, variable (0-3): copy the result word to a variable. */
static RecompReturn ActorOpVariableFromResult(CpuState *cpu) {
    LdaDpLongY(cpu, 0x9bc4, SCRIPT_BASE);
    AndImm(cpu, 0x9bc6, 0xff);
    LdaWordTable(cpu, 0x9bc9, ACTOR_VARIABLES);
    AdcDp(cpu, 0x9bcf, SCRIPT_ACTOR);
    StaDp(cpu, 0x9bd1, SCRIPT_POINTER);
    LdxDp(cpu, 0x9bd3, SCRIPT_THREAD);
    LdaAbsX(cpu, 0x9bd5, THREAD_RESULT);
    StaDpInd(cpu, 0x9bd8, SCRIPT_POINTER);
    Iny(cpu, 0x9bda);
    return Rts(cpu, 0x9bdb);
}

/* $80:9BDC: Opcode $20, variable (0-3): copy a variable to the result word. */
static RecompReturn ActorOpResultFromVariable(CpuState *cpu) {
    LdaDpLongY(cpu, 0x9bdc, SCRIPT_BASE);
    AndImm(cpu, 0x9bde, 0xff);
    LdaWordTable(cpu, 0x9be1, ACTOR_VARIABLES);
    AdcDp(cpu, 0x9be7, SCRIPT_ACTOR);
    Tax(cpu, 0x9be9);
    LdaAbsX(cpu, 0x9bea, 0x00);
    LdxDp(cpu, 0x9bed, SCRIPT_THREAD);
    StaAbsX(cpu, 0x9bef, THREAD_RESULT);
    Iny(cpu, 0x9bf2);
    return Rts(cpu, 0x9bf3);
}

/* $80:9BF4: Opcode $21, variable (0-3): sleep for as many frames as the variable says. */
static RecompReturn ActorOpWaitVariable(CpuState *cpu) {
    LdaDpLongY(cpu, 0x9bf4, SCRIPT_BASE);
    AndImm(cpu, 0x9bf6, 0xff);
    LdaWordTable(cpu, 0x9bf9, ACTOR_VARIABLES);
    AdcDp(cpu, 0x9bff, SCRIPT_ACTOR);
    Tax(cpu, 0x9c01);
    LdaAbsX(cpu, 0x9c02, 0x00);
    LdxDp(cpu, 0x9c05, SCRIPT_THREAD);
    StaAbsX(cpu, 0x9c07, THREAD_DELAY);
    Iny(cpu, 0x9c0a);
    return Rts(cpu, 0x9c0b);
}

/* $80:9C0C: Opcode $26, variable (0-3): set the pose to a variable. */
static RecompReturn ActorOpPoseFromVariable(CpuState *cpu) {
    LdaDpLongY(cpu, 0x9c0c, SCRIPT_BASE);
    AndImm(cpu, 0x9c0e, 0xff);
    LdaWordTable(cpu, 0x9c11, ACTOR_VARIABLES);
    AdcDp(cpu, 0x9c17, SCRIPT_ACTOR);
    Tax(cpu, 0x9c19);
    LdaAbsX(cpu, 0x9c1a, 0x00);
    LdxDp(cpu, 0x9c1d, SCRIPT_ACTOR);
    StaAbsX(cpu, 0x9c1f, ACTOR_POSE);
    Iny(cpu, 0x9c22);
    return Rts(cpu, 0x9c23);
}

/* $80:9C24: Opcode $22, address in bank $80: set the routine that draws the actor. */
static RecompReturn ActorOpDrawCallback(CpuState *cpu) {
    LdaDpLongY(cpu, 0x9c24, SCRIPT_BASE);
    LdxDp(cpu, 0x9c26, SCRIPT_ACTOR);
    StaAbsX(cpu, 0x9c28, ACTOR_DRAW_CALLBACK);
    Iny(cpu, 0x9c2b);
    Iny(cpu, 0x9c2c);
    return Rts(cpu, 0x9c2d);
}

/* $80:9C2E: Opcode $23, address in bank $80: set the routine that makes the screen place. */
static RecompReturn ActorOpPlaceCallback(CpuState *cpu) {
    LdaDpLongY(cpu, 0x9c2e, SCRIPT_BASE);
    LdxDp(cpu, 0x9c30, SCRIPT_ACTOR);
    StaAbsX(cpu, 0x9c32, ACTOR_PLACE_CALLBACK);
    Iny(cpu, 0x9c35);
    Iny(cpu, 0x9c36);
    return Rts(cpu, 0x9c37);
}

/* $80:9C38: Opcode $25, address in bank $80: set the routine that moves the actor. */
static RecompReturn ActorOpMoveCallback(CpuState *cpu) {
    LdaDpLongY(cpu, 0x9c38, SCRIPT_BASE);
    LdxDp(cpu, 0x9c3a, SCRIPT_ACTOR);
    StaAbsX(cpu, 0x9c3c, ACTOR_MOVE_CALLBACK);
    Iny(cpu, 0x9c3f);
    Iny(cpu, 0x9c40);
    return Rts(cpu, 0x9c41);
}

/* $80:9C42: Take the first free actor whose slot is in the allowed range, if a thread is
 * free too. Returns X = slot and carry clear; carry set if there is none. */
static RecompReturn ActorTake(CpuState *cpu) {
    LdaAbs(cpu, 0x9c42, ACTOR_THREAD_FREE);
    if (!Bmi(cpu, 0x9c45)) {
        LdyImm(cpu, 0x9c47, ACTOR_NONE);
        LdaAbs(cpu, 0x9c4a, ACTOR_FREE);
        if (!Bmi(cpu, 0x9c4d)) {
            do {
                /* Look for a free slot in the allowed range. */
                Tax(cpu, 0x9c4f);
                CpxAbs(cpu, 0x9c50, ACTOR_SLOT_FIRST);
                if (!Bcc(cpu, 0x9c53)) {
                    CpxAbs(cpu, 0x9c55, ACTOR_SLOT_LIMIT);
                    if (Bcc(cpu, 0x9c58)) goto take_actor;
                }
                Txy(cpu, 0x9c5a);
                LdaAbsX(cpu, 0x9c5b, ACTOR_NEXT);
            } while (Bpl(cpu, 0x9c5e));
        }
    }
    Sec(cpu, 0x9c60);
    return Rts(cpu, 0x9c61);
take_actor:
    /* Take it out of the free list, at the head or in the middle. */
    Tya(cpu, 0x9c62);
    if (!Bpl(cpu, 0x9c63)) {
        LdaAbsX(cpu, 0x9c65, ACTOR_NEXT);
        StaAbs(cpu, 0x9c68, ACTOR_FREE);
        Clc(cpu, 0x9c6b);
        return Rts(cpu, 0x9c6c);
    }
    LdaAbsX(cpu, 0x9c6d, ACTOR_NEXT);
    StaAbsY(cpu, 0x9c70, ACTOR_NEXT);
    Clc(cpu, 0x9c73);
    return Rts(cpu, 0x9c74);
}

/* $80:9C75: X = actor. ActorFree for callers in other banks. No caller was found. */
static RecompReturn ActorFreeLong(CpuState *cpu) {
    GUEST_CALL(JsrBody(cpu, 0x9c75, ActorFree));
    return Rtl(cpu, 0x9c78);
}

/* $80:9C79: X = actor. Free it with its threads and take it off the list. Does nothing to a
 * free slot. Keeps A, X and Y. */
static RecompReturn ActorFree(CpuState *cpu) {
    Pha(cpu, 0x9c79);
    LdaAbsX(cpu, 0x9c7a, ACTOR_SCRIPT);
    if (!Bmi(cpu, 0x9c7d)) {
        Phy(cpu, 0x9c7f);
        SetAbsX(cpu, 0x9c80, ACTOR_SCRIPT, ACTOR_NONE);
        GUEST_CALL(JsrBody(cpu, 0x9c86, ActorUpdateClear));
        GUEST_CALL(JsrBody(cpu, 0x9c89, ActorThreadsFree));
        GUEST_CALL(JsrBody(cpu, 0x9c8c, ActorUnlink));
        GUEST_CALL(JsrBody(cpu, 0x9c8f, ActorRelease));
        Ply(cpu, 0x9c92);
    }
    Pla(cpu, 0x9c93);
    return Rts(cpu, 0x9c94);
}

/* $80:9C95: X = actor. Put it at the end of the list of active actors. */
static RecompReturn ActorAppend(CpuState *cpu) {
    SetAbsX(cpu, 0x9c95, ACTOR_NEXT, ACTOR_NONE);
    Txa(cpu, 0x9c9b);
    LdxAbs(cpu, 0x9c9c, ACTOR_FIRST);
    if (!Bpl(cpu, 0x9c9f)) {
        StaAbs(cpu, 0x9ca1, ACTOR_FIRST);
        Bra(cpu, 0x9ca4);
    } else {
        do {
            /* Go to the last actor and link this one to it. */
            Txy(cpu, 0x9ca6);
            LdxAbsY(cpu, 0x9ca7, ACTOR_NEXT);
        } while (Bpl(cpu, 0x9caa));
        StaAbsY(cpu, 0x9cac, ACTOR_NEXT);
    }
    Tax(cpu, 0x9caf);
    return Rts(cpu, 0x9cb0);
}

/* $80:9CB1: X = actor. Take it off the list of active actors. If it was the next one to run
 * this frame, its successor is. */
static RecompReturn ActorUnlink(CpuState *cpu) {
    GUEST_CALL(JsrBody(cpu, 0x9cb1, ActorBefore));
    LdaAbsX(cpu, 0x9cb4, ACTOR_NEXT);
    CpyImm(cpu, 0x9cb7, ACTOR_NONE);
    if (!Beq(cpu, 0x9cba)) {
        StaAbsY(cpu, 0x9cbc, ACTOR_NEXT);
        Bra(cpu, 0x9cbf);
    } else {
        StaAbs(cpu, 0x9cc1, ACTOR_FIRST);
    }
    /* Keep the list walk of this frame going. */
    CpxAbs(cpu, 0x9cc4, ACTOR_NEXT_TO_RUN);
    if (!Bne(cpu, 0x9cc7)) StaAbs(cpu, 0x9cc9, ACTOR_NEXT_TO_RUN);
    return Rts(cpu, 0x9ccc);
}

/* $80:9CCD: X = actor. Put its slot at the head of the free list. */
static RecompReturn ActorRelease(CpuState *cpu) {
    LdaAbs(cpu, 0x9ccd, ACTOR_FREE);
    StaAbsX(cpu, 0x9cd0, ACTOR_NEXT);
    StxAbs(cpu, 0x9cd3, ACTOR_FREE);
    return Rts(cpu, 0x9cd6);
}

/* $80:9CD7: X = actor. Put all its threads at the head of the free list. */
static RecompReturn ActorThreadsFree(CpuState *cpu) {
    LdaAbsX(cpu, 0x9cd7, ACTOR_THREAD);
    if (!Bmi(cpu, 0x9cda)) {
        Phx(cpu, 0x9cdc);
        LdaAbs(cpu, 0x9cdd, ACTOR_THREAD_FREE);
        Pha(cpu, 0x9ce0);
        LdaAbsX(cpu, 0x9ce1, ACTOR_THREAD);
        StaAbs(cpu, 0x9ce4, ACTOR_THREAD_FREE);
        do {
            /* Find the last thread of the actor and link the old free list to it. */
            Tax(cpu, 0x9ce7);
            LdaAbsX(cpu, 0x9ce8, THREAD_NEXT);
        } while (Bpl(cpu, 0x9ceb));
        Pla(cpu, 0x9ced);
        StaAbsX(cpu, 0x9cee, THREAD_NEXT);
        Plx(cpu, 0x9cf1);
    }
    return Rts(cpu, 0x9cf2);
}

/* $80:9CF3: X = actor. Returns Y = the actor before it in the active list, $FFFF if it is
 * the first. */
static RecompReturn ActorBefore(CpuState *cpu) {
    StxDp(cpu, 0x9cf3, SEARCHED_ACTOR);
    LdyImm(cpu, 0x9cf5, ACTOR_NONE);
    LdxAbs(cpu, 0x9cf8, ACTOR_FIRST);
    for (;;) {
        CpxDp(cpu, 0x9cfb, SEARCHED_ACTOR);
        if (Beq(cpu, 0x9cfd)) break;
        Txy(cpu, 0x9cff);
        LdaAbsX(cpu, 0x9d00, ACTOR_NEXT);
        Tax(cpu, 0x9d03);
        Bra(cpu, 0x9d04);
    }
    LdxDp(cpu, 0x9d06, SEARCHED_ACTOR);
    return Rts(cpu, 0x9d08);
}

/* $80:9D09: Take a free thread. Returns Y = its slot and carry clear; carry set if there is
 * none. */
static RecompReturn ActorThreadTake(CpuState *cpu) {
    LdyAbs(cpu, 0x9d09, ACTOR_THREAD_FREE);
    if (!Bpl(cpu, 0x9d0c)) {
        Sec(cpu, 0x9d0e);
        return Rts(cpu, 0x9d0f);
    }
    LdaAbsY(cpu, 0x9d10, THREAD_NEXT);
    StaAbs(cpu, 0x9d13, ACTOR_THREAD_FREE);
    Clc(cpu, 0x9d16);
    return Rts(cpu, 0x9d17);
}

/* $80:9D18: X = actor, Y = one of its threads. Take the thread off its list and free it. */
static RecompReturn ActorThreadFree(CpuState *cpu) {
    GUEST_CALL(JsrBody(cpu, 0x9d18, ActorThreadUnlink));
    LdaAbs(cpu, 0x9d1b, ACTOR_THREAD_FREE);
    StaAbsY(cpu, 0x9d1e, THREAD_NEXT);
    StyAbs(cpu, 0x9d21, ACTOR_THREAD_FREE);
    return Rts(cpu, 0x9d24);
}

/* $80:9D25: X = actor, Y = one of its threads. Take it off the list of the actor. Returns A
 * = the thread after it. If it was the next one to run this frame, its successor is. */
static RecompReturn ActorThreadUnlink(CpuState *cpu) {
    Phx(cpu, 0x9d25);
    GUEST_CALL(JsrBody(cpu, 0x9d26, ActorThreadBefore));
    LdaAbsY(cpu, 0x9d29, THREAD_NEXT);
    CpxImm(cpu, 0x9d2c, ACTOR_NONE);
    if (!Beq(cpu, 0x9d2f)) {
        StaAbsX(cpu, 0x9d31, THREAD_NEXT);
        Plx(cpu, 0x9d34);
        Bra(cpu, 0x9d35);
    } else {
        Plx(cpu, 0x9d37);
        StaAbsX(cpu, 0x9d38, ACTOR_THREAD);
    }
    /* Keep the list walk of this frame going. */
    CpyAbs(cpu, 0x9d3b, THREAD_NEXT_TO_RUN);
    if (!Bne(cpu, 0x9d3e)) StaAbs(cpu, 0x9d40, THREAD_NEXT_TO_RUN);
    return Rts(cpu, 0x9d43);
}

/* $80:9D44: X = actor, Y = one of its threads. Returns X = the thread before it, $FFFF if it
 * is the first. */
static RecompReturn ActorThreadBefore(CpuState *cpu) {
    StyDp(cpu, 0x9d44, SEARCHED_THREAD);
    LdyAbsX(cpu, 0x9d46, ACTOR_THREAD);
    LdxImm(cpu, 0x9d49, ACTOR_NONE);
    for (;;) {
        CpyDp(cpu, 0x9d4c, SEARCHED_THREAD);
        if (Beq(cpu, 0x9d4e)) break;
        Tyx(cpu, 0x9d50);
        LdaAbsY(cpu, 0x9d51, THREAD_NEXT);
        Tay(cpu, 0x9d54);
        Bra(cpu, 0x9d55);
    }
    LdyDp(cpu, 0x9d57, SEARCHED_THREAD);
    return Rts(cpu, 0x9d59);
}

/* $80:9D5A: X = actor, Y = one of its threads. Returns A = its position in the actor's list,
 * from 0. No caller was found. */
static RecompReturn ActorThreadNumber(CpuState *cpu) {
    enum { THREADS_BEFORE = 0x00 };
    StyDp(cpu, 0x9d5a, SCRIPT_KEPT_PLACE);
    StzDp(cpu, 0x9d5c, THREADS_BEFORE);
    LdaAbsX(cpu, 0x9d5e, ACTOR_THREAD);
    CmpDp(cpu, 0x9d61, SCRIPT_KEPT_PLACE);
    if (!Beq(cpu, 0x9d63)) {
        do {
            IncDp(cpu, 0x9d65, THREADS_BEFORE);
            Tay(cpu, 0x9d67);
            LdaAbsY(cpu, 0x9d68, THREAD_NEXT);
            CmpDp(cpu, 0x9d6b, SCRIPT_KEPT_PLACE);
        } while (Bne(cpu, 0x9d6d));
    }
    LdaDp(cpu, 0x9d6f, THREADS_BEFORE);
    return Rts(cpu, 0x9d71);
}

/* $80:9D72: X = actor, A = position in its list of threads, from 0. Returns Y = that thread.
 * No caller was found. */
static RecompReturn ActorThreadByNumber(CpuState *cpu) {
    LdyAbsX(cpu, 0x9d72, ACTOR_THREAD);
    DecA(cpu, 0x9d75);
    if (!Bmi(cpu, 0x9d76)) {
        do {
            LdaAbsY(cpu, 0x9d78, THREAD_NEXT);
            Tay(cpu, 0x9d7b);
            DecA(cpu, 0x9d7c);
        } while (Bpl(cpu, 0x9d7d));
    }
    return Rts(cpu, 0x9d7f);
}

/* $80:9D80: Y = offset in the script. Returns A = the byte there, and Y one further. For
 * machine code called by a script. No caller was found. */
static RecompReturn ActorScriptByte(CpuState *cpu) {
    LdaDpLongY(cpu, 0x9d80, SCRIPT_BASE);
    Iny(cpu, 0x9d82);
    AndImm(cpu, 0x9d83, 0xff);
    return Rtl(cpu, 0x9d86);
}

/* $80:9D87: ActorScriptByte for callers in this bank. No caller was found. */
static RecompReturn ActorScriptByteNear(CpuState *cpu) {
    LdaDpLongY(cpu, 0x9d87, SCRIPT_BASE);
    Iny(cpu, 0x9d89);
    AndImm(cpu, 0x9d8a, 0xff);
    return Rts(cpu, 0x9d8d);
}

/* $80:9D8E: Y = offset in the script. Returns A = the word there, and Y two further. For
 * machine code called by a script. No caller was found. */
static RecompReturn ActorScriptWord(CpuState *cpu) {
    LdaDpLongY(cpu, 0x9d8e, SCRIPT_BASE);
    Iny(cpu, 0x9d90);
    Iny(cpu, 0x9d91);
    return Rtl(cpu, 0x9d92);
}

/* $80:9D93: ActorScriptWord for callers in this bank. No caller was found. */
static RecompReturn ActorScriptWordNear(CpuState *cpu) {
    LdaDpLongY(cpu, 0x9d93, SCRIPT_BASE);
    Iny(cpu, 0x9d95);
    Iny(cpu, 0x9d96);
    return Rts(cpu, 0x9d97);
}

/* $80:9D98: Jump to the long address in ACTOR_CALL, which returns to the caller of this
 * routine. */
static RecompReturn ActorCallNative(CpuState *cpu) {
    return JmlAway(cpu, 0x9d98, ACTOR_CALL);
}

/* $80:9D9B: X = actor. Point its update callback at an RTL, so that it does nothing. */
static RecompReturn ActorUpdateClear(CpuState *cpu) {
    SetAbsX(cpu, 0x9d9b, ACTOR_UPDATE, ACTOR_IDLE_RTL);
    SetAbsX(cpu, 0x9da1, ACTOR_UPDATE_BANK, 0x80);
    return Rts(cpu, 0x9da7);
}

/* $80:9DA8: The default background callback: does nothing. The code after it would move the
 * backgrounds and set the scroll registers, but this RTS keeps it from running. */
static RecompReturn ActorBackgroundsIdle(CpuState *cpu) {
    return Rts(cpu, 0x9da8);
}

/* $80:9DA9: The background callback that the RTS of ActorBackgroundsIdle hides: add the
 * velocities to the four backgrounds and copy their places to the scroll shadows, with
 * interrupts off meanwhile. Does nothing while BACKGROUNDS_HELD is set. Nothing reaches it. */
static RecompReturn ActorBackgroundsMove(CpuState *cpu) {
    enum {
        BACKGROUNDS_HELD = 0x0ffe, DISPLAY_SHADOW = 0x7d, BG_SCROLL_X = 0x86, BG_SCROLL_Y = 0x88,
    };
    LdaAbs(cpu, 0x9da9, BACKGROUNDS_HELD);
    if (!Beq(cpu, 0x9dac)) {
        JmpAbs(cpu, 0x9dae);
    } else {
        LdxImm(cpu, 0x9db1, 6);
        do {
            /* The four backgrounds: fraction and whole of X, then of Y. */
            LdaAbsX(cpu, 0x9db4, ACTOR_BACKGROUND_X_FRACTION);
            AddAbsX(cpu, 0x9db7, ACTOR_BACKGROUND_VELOCITY_X_FRACTION);
            StaAbsX(cpu, 0x9dbb, ACTOR_BACKGROUND_X_FRACTION);
            LdaAbsX(cpu, 0x9dbe, ACTOR_BACKGROUND_X);
            AdcAbsX(cpu, 0x9dc1, ACTOR_BACKGROUND_VELOCITY_X);
            StaAbsX(cpu, 0x9dc4, ACTOR_BACKGROUND_X);
            LdaAbsX(cpu, 0x9dc7, ACTOR_BACKGROUND_Y_FRACTION);
            AddAbsX(cpu, 0x9dca, ACTOR_BACKGROUND_VELOCITY_Y_FRACTION);
            StaAbsX(cpu, 0x9dce, ACTOR_BACKGROUND_Y_FRACTION);
            LdaAbsX(cpu, 0x9dd1, ACTOR_BACKGROUND_Y);
            AdcAbsX(cpu, 0x9dd4, ACTOR_BACKGROUND_VELOCITY_Y);
            StaAbsX(cpu, 0x9dd7, ACTOR_BACKGROUND_Y);
            Dex(cpu, 0x9dda);
            Dex(cpu, 0x9ddb);
        } while (Bpl(cpu, 0x9ddc));
        Sep(cpu, 0x9dde, 0x20);
        /* NMI and pad reading off, so that the NMI never sees half of the scroll values. */
        Pha(cpu, 0x9de0);
        LdaAbs(cpu, 0x9de1, DISPLAY_SHADOW);
        AndImm(cpu, 0x9de4, 0x7f);
        StaAbs(cpu, 0x9de6, DISPLAY_SHADOW);
        StaLong(cpu, 0x9de9, NMITIMEN);
        Pla(cpu, 0x9ded);
        Rep(cpu, 0x9dee, 0x20);
        for (unsigned i = 0; i < 4; ++i) {
            LdaAbs(cpu, (uint16_t)(0x9df0 + 6 * i), (uint16_t)(ACTOR_BACKGROUND_X + 2 * i));
            StaAbs(cpu, (uint16_t)(0x9df3 + 6 * i), (uint16_t)(BG_SCROLL_X + 4 * i));
        }
        for (unsigned i = 0; i < 4; ++i) {
            LdaAbs(cpu, (uint16_t)(0x9e08 + 6 * i), (uint16_t)(ACTOR_BACKGROUND_Y + 2 * i));
            StaAbs(cpu, (uint16_t)(0x9e0b + 6 * i), (uint16_t)(BG_SCROLL_Y + 4 * i));
        }
        Sep(cpu, 0x9e20, 0x20);
        /* NMI and pad reading on again. */
        Pha(cpu, 0x9e22);
        LdaAbs(cpu, 0x9e23, DISPLAY_SHADOW);
        OraImm(cpu, 0x9e26, 0x81);
        StaAbs(cpu, 0x9e28, DISPLAY_SHADOW);
        StaLong(cpu, 0x9e2b, NMITIMEN);
        Pla(cpu, 0x9e2f);
        Rep(cpu, 0x9e30, 0x20);
    }
    return Rts(cpu, 0x9e32);
}

/* $80:9E33: The default move callback: add the velocity to X and Y. Z stays. */
static RecompReturn ActorMove(CpuState *cpu) {
    LdxDp(cpu, 0x9e33, SCRIPT_ACTOR);
    LdaAbsX(cpu, 0x9e35, ACTOR_X_FRACTION);
    AddAbsX(cpu, 0x9e38, ACTOR_VELOCITY_X_FRACTION);
    StaAbsX(cpu, 0x9e3c, ACTOR_X_FRACTION);
    LdaAbsX(cpu, 0x9e3f, ACTOR_X);
    AdcAbsX(cpu, 0x9e42, ACTOR_VELOCITY_X);
    StaAbsX(cpu, 0x9e45, ACTOR_X);
    LdaAbsX(cpu, 0x9e48, ACTOR_Y_FRACTION);
    AddAbsX(cpu, 0x9e4b, ACTOR_VELOCITY_Y_FRACTION);
    StaAbsX(cpu, 0x9e4f, ACTOR_Y_FRACTION);
    LdaAbsX(cpu, 0x9e52, ACTOR_Y);
    AdcAbsX(cpu, 0x9e55, ACTOR_VELOCITY_Y);
    StaAbsX(cpu, 0x9e58, ACTOR_Y);
    return Rts(cpu, 0x9e5b);
}

/* $80:9E5C: The default place callback: screen place = place of the actor less background 1
 * of the engine. */
static RecompReturn ActorPlace(CpuState *cpu) {
    LdxDp(cpu, 0x9e5c, SCRIPT_ACTOR);
    LdaAbsX(cpu, 0x9e5e, ACTOR_X_FRACTION);
    SubAbs(cpu, 0x9e61, ACTOR_BACKGROUND_X_FRACTION);
    LdaAbsX(cpu, 0x9e65, ACTOR_X);
    SbcAbs(cpu, 0x9e68, ACTOR_BACKGROUND_X);
    StaAbsX(cpu, 0x9e6b, ACTOR_SCREEN_X);
    LdaAbsX(cpu, 0x9e6e, ACTOR_Y_FRACTION);
    SubAbs(cpu, 0x9e71, ACTOR_BACKGROUND_Y_FRACTION);
    LdaAbsX(cpu, 0x9e75, ACTOR_Y);
    SbcAbs(cpu, 0x9e78, ACTOR_BACKGROUND_Y);
    StaAbsX(cpu, 0x9e7b, ACTOR_SCREEN_Y);
    return Rts(cpu, 0x9e7e);
}

/* $80:9E7F: A place callback for actors that do not scroll: the screen place is the place of
 * the actor. No use was found. */
static RecompReturn ActorPlaceFixed(CpuState *cpu) {
    LdxDp(cpu, 0x9e7f, SCRIPT_ACTOR);
    LdaAbsX(cpu, 0x9e81, ACTOR_X);
    StaAbsX(cpu, 0x9e84, ACTOR_SCREEN_X);
    LdaAbsX(cpu, 0x9e87, ACTOR_Y);
    StaAbsX(cpu, 0x9e8a, ACTOR_SCREEN_Y);
    return Rts(cpu, 0x9e8d);
}

/* $80:9F0B: The default frame callback: does nothing. */
static RecompReturn ActorFrameIdle(CpuState *cpu) {
    return Rts(cpu, 0x9f0b);
}

const KdcRoutine kdc_actor_engine_routines[] = {
    { 0x80933c, 3, 0, ActorsReset, NULL },
    { 0x8093c3, 3, 0, ActorCreateDefault, NULL },
    { 0x8093dd, 3, 0, ActorCreate, NULL },
    { 0x80944f, 3, 0, ActorScriptRestart, NULL },
    { 0x809461, 3, 0, ActorScriptStart, NULL },
    { 0x80948f, 3, 0, ActorScriptReplace, NULL },
    { 0x8094aa, 3, 0, ActorThreadStart, NULL },
    { 0x8094c7, 3, 0, ActorsRun, RESUMES(0x94e5, 0x94f0, 0x94f6, 0x9500, 0x9503, 0x951a, 0x9542) },
    { 0x80954b, 2, 0, ActorThreadsRun, RESUMES(0x955e) },
    { 0x809564, 2, 0, ActorThreadRun, RESUMES(0x958c, 0x95a2) },
    { 0x809640, 2, 0, ActorOpEnd, NULL },
    { 0x809651, 2, 0, ActorOpLoopStart, NULL },
    { 0x809655, 2, 0, ActorLoopPush, NULL },
    { 0x80966e, 2, 0, ActorOpLoopStartResult, NULL },
    { 0x809675, 2, 0, ActorOpLoopEnd, NULL },
    { 0x809697, 2, 0, ActorOpJump, NULL },
    { 0x80969b, 2, 0, ActorOpJumpLong, NULL },
    { 0x8096a6, 2, 0, ActorOpCall, NULL },
    { 0x8096bd, 2, 0, ActorOpReturn, NULL },
    { 0x8096d3, 2, 0, ActorOpCallLong, NULL },
    { 0x8096f8, 2, 0, ActorOpReturnLong, NULL },
    { 0x809711, 2, 0, ActorOpWait, NULL },
    { 0x80971d, 2, 0, ActorOpPose, NULL },
    { 0x809731, 2, 0, ActorOpSetX, NULL },
    { 0x809741, 2, 0, ActorOpSetY, NULL },
    { 0x809751, 2, 0, ActorOpSetZ, NULL },
    { 0x809761, 2, 0, ActorOpSetPlace, NULL },
    { 0x809785, 2, 0, ActorOpVelocityX, NULL },
    { 0x8097a3, 2, 0, ActorOpVelocityY, NULL },
    { 0x8097c1, 2, 0, ActorOpVelocityZ, NULL },
    { 0x8097df, 2, 0, ActorOpAddVelocityX, NULL },
    { 0x809804, 2, 0, ActorOpAddVelocityY, NULL },
    { 0x809829, 2, 0, ActorOpAddVelocityZ, NULL },
    { 0x80984e, 2, 0, ActorOpBackgroundX, NULL },
    { 0x809861, 2, 0, ActorOpBackgroundY, NULL },
    { 0x809874, 2, 0, ActorOpBackgroundVelocityX, NULL },
    { 0x809898, 2, 0, ActorOpBackgroundVelocityY, NULL },
    { 0x8098bc, 2, 0, ActorOpBackgroundAddVelocityX, NULL },
    { 0x8098e7, 2, 0, ActorOpBackgroundAddVelocityY, NULL },
    { 0x809912, 2, 0, ActorOpAddX, NULL },
    { 0x809920, 2, 0, ActorOpAddY, NULL },
    { 0x80992e, 2, 0, ActorOpAddZ, NULL },
    { 0x80993c, 2, 0, ActorOpBackgroundAddX, NULL },
    { 0x809950, 2, 0, ActorOpBackgroundAddY, NULL },
    { 0x809964, 2, 0, ActorOpStop, NULL },
    { 0x809979, 2, 0, ActorOpBackgroundStop, NULL },
    { 0x80998e, 2, 0, ActorOpBucket, NULL },
    { 0x80999a, 2, 0, ActorOpNative, RESUMES(0x99b2) },
    { 0x8099ba, 2, 0, ActorOpJumpIfZero, NULL },
    { 0x8099c8, 2, 0, ActorOpJumpIfNot, NULL },
    { 0x8099d6, 2, 0, ActorOpJumpTable, NULL },
    { 0x8099f0, 2, 0, ActorTableJump, NULL },
    { 0x8099fb, 2, 0, ActorOpCallTable, NULL },
    { 0x809a20, 2, 0, ActorOpEndThread, NULL },
    { 0x809a24, 2, 0, ActorThreadEnd, NULL },
    { 0x809a3a, 2, 0, ActorOpStartThread, NULL },
    { 0x809a6b, 2, 0, ActorOpEndNextThread, NULL },
    { 0x809a74, 2, 0, ActorOpUpdate, NULL },
    { 0x809a88, 2, 0, ActorOpHalt, NULL },
    { 0x809a92, 2, 0, ActorOpPoseNext, NULL },
    { 0x809a98, 2, 0, ActorOpPosePrevious, NULL },
    { 0x809a9e, 2, 0, ActorOpPoseAdd, NULL },
    { 0x809ab6, 2, 0, ActorOpChangeByte, RESUMES(WITH_STATUS(0x9ad7, 0x20)) },
    { 0x809ada, 0, 0, ActorOpChangeVariable, NULL },
    { 0x809aea, 0, 0, ActorOpChangeResult, NULL },
    { 0x809af2, 0, 0, ActorOpChangeWord, NULL },
    { 0x809af5, 0, 0, ActorWordChange, NULL },
    { 0x809b35, 2, 0, ActorOpSetVariable, NULL },
    { 0x809b54, 2, 0, ActorOpUpdateNone, NULL },
    { 0x809b5a, 2, 0, ActorOpStoreByte, NULL },
    { 0x809b6a, 2, 0, ActorOpStoreWord, NULL },
    { 0x809b77, 2, 0, ActorOpLeaveIfZero, NULL },
    { 0x809b7e, 2, 0, ActorLoopLeave, NULL },
    { 0x809b8f, 2, 0, ActorOpLeaveIfNot, NULL },
    { 0x809b98, 2, 0, ActorOpPictures, NULL },
    { 0x809bac, 2, 0, ActorOpResult, NULL },
    { 0x809bb6, 2, 0, ActorOpResultLoad, NULL },
    { 0x809bc4, 2, 0, ActorOpVariableFromResult, NULL },
    { 0x809bdc, 2, 0, ActorOpResultFromVariable, NULL },
    { 0x809bf4, 2, 0, ActorOpWaitVariable, NULL },
    { 0x809c0c, 2, 0, ActorOpPoseFromVariable, NULL },
    { 0x809c24, 2, 0, ActorOpDrawCallback, NULL },
    { 0x809c2e, 2, 0, ActorOpPlaceCallback, NULL },
    { 0x809c38, 2, 0, ActorOpMoveCallback, NULL },
    { 0x809c42, 2, 0, ActorTake, NULL },
    { 0x809c75, 3, 0, ActorFreeLong, NULL },
    { 0x809c79, 2, 0, ActorFree, NULL },
    { 0x809c95, 2, 0, ActorAppend, NULL },
    { 0x809cb1, 2, 0, ActorUnlink, NULL },
    { 0x809ccd, 2, 0, ActorRelease, NULL },
    { 0x809cd7, 2, 0, ActorThreadsFree, NULL },
    { 0x809cf3, 2, 0, ActorBefore, NULL },
    { 0x809d09, 2, 0, ActorThreadTake, NULL },
    { 0x809d18, 2, 0, ActorThreadFree, NULL },
    { 0x809d25, 2, 0, ActorThreadUnlink, NULL },
    { 0x809d44, 2, 0, ActorThreadBefore, NULL },
    { 0x809d5a, 2, 0, ActorThreadNumber, NULL },
    { 0x809d72, 2, 0, ActorThreadByNumber, NULL },
    { 0x809d80, 3, 0, ActorScriptByte, NULL },
    { 0x809d87, 2, 0, ActorScriptByteNear, NULL },
    { 0x809d8e, 3, 0, ActorScriptWord, NULL },
    { 0x809d93, 2, 0, ActorScriptWordNear, NULL },
    { 0x809d98, 0, 0, ActorCallNative, NULL },
    { 0x809d9b, 2, 0, ActorUpdateClear, NULL },
    { 0x809da8, 2, 0, ActorBackgroundsIdle, NULL },
    { 0x809da9, 2, 0, ActorBackgroundsMove, NULL },
    { 0x809e33, 2, 0, ActorMove, NULL },
    { 0x809e5c, 2, 0, ActorPlace, NULL },
    { 0x809e7f, 2, 0, ActorPlaceFixed, NULL },
    { 0x809f0b, 2, 0, ActorFrameIdle, NULL },
};
const unsigned kdc_actor_engine_routine_count =
    sizeof(kdc_actor_engine_routines) / sizeof(kdc_actor_engine_routines[0]);
