/* The five save files and the score records in battery memory, $81:C310-$81:CAB6 and
 * $81:F4DB-$81:FBF4.
 *
 * Bank $70 holds, for each file: the course it has reached (or $9999 when the file is
 * empty), a word of flags, a number that tells how old the file is, a picture that the
 * player drew, and four bytes for each of 16 courses: times played and the medal. A checksum
 * covers all of it except the age and the picture, plus every record that belongs to the
 * file. Files with a wrong sum are erased at reset, before a course is chosen and after each
 * hole.
 *
 * Each course has 25 records of 14 bytes: owner (a file, called a member by the score
 * cards), total, times played, last place, and the strokes of eight holes. Five more in ROM
 * belong to members 5-9. A list of 30 bytes per course gives the order of all 30: 0-24 are
 * saved records, 25-29 those of the ROM.
 *
 * The medal words also decide what is unlocked: six words are set when all eight courses of
 * a set have at least the first, second or third medal. Sorting uses $6B90 for the records
 * and $39DA for their offsets, which other code uses for the course and for the points of
 * the aim preview.
 *
 * docs/save-files.md. */
#include "decomp_course_scenes.h"
#include "decomp_scene_memory.h"
#include "decomp_scene_ops.h"

enum {
    /* Memory and tables. */
    SORT_OFFSETS = 0x39da,                  /* for each place, the offset of its record */
    RECORD_BUFFER_TOTAL = 0x6b91, RECORD_BUFFER_PLAYS = 0x6b93, RECORD_BUFFER_PLACE = 0x6b95,
    RECORD_BUFFER_STROKES = 0x6b96,
    SAVED_CHECKSUM = 0x70020e, SAVED_PLAYS = 0x700218,
    CLEARED_BLOCK = 0x701938,               /* 32 bytes that nothing is known to read */
    SAVED_RECORD_ORDER_NEXT = 0x701959, FAR_FILE_COUNT = 0x701b3a,
    NEXT_COURSE_ORDER_OFFSETS = 0x81c3f6,

    /* Direct page, at $1E00 here. */
    DIRECT_PAGE = 0x1e00,
    RECORDS_OFFSET = 0x08,                  /* for RecordsSort: the course's saved records */

    /* Values. */
    NEWS_MEDAL = 1, NEWS_COURSE = 2, FLAG_SET_FINISHED = 4, FILES = 5, NEWS_FINISHED = 6,
    EXTRA_FIRST_COURSE = 8, FLAG_EXTRA_FINISHED = 8, NEWS_RECORD = 8, RECORD_BYTES = 0xe,
    COURSES = 0x10, SAVED_RECORDS = 0x19, COURSE_RECORDS = 0x1e, MOST_STROKES = 0x63,
    STROKES_TOO_MANY = 0x64, LAST_RECORD = 0x150, ALL_SAVED_RECORDS = 0x190, MOST_PLAYS = 0x3e8,
    SAVED_RECORDS_BYTES = 0x15e, ROM_RECORDS_BYTES = 0x46,   /* for one course */
    ALL_SAVED_RECORD_WORDS = 0xaf0, CHECKSUM_START = 0x1357, NO_RECORD = 0x4444, NO_FILE = 0x9999,
};

static RecompReturn SaveSharedReset(CpuState *cpu);
static RecompReturn SaveChecksumsWrite(CpuState *cpu);
static RecompReturn SaveFilesRenumber(CpuState *cpu);
static RecompReturn MedalForTotal(CpuState *cpu);
static RecompReturn SavedMedalLoad(CpuState *cpu);
static RecompReturn UnlocksOfFile(CpuState *cpu);
static RecompReturn RecordEnter(CpuState *cpu);
static RecompReturn RecordsSortCourse(CpuState *cpu);
static RecompReturn RecordsSort(CpuState *cpu);

/* $81:C310: At reset: erase each file that is not valid, count the files, put the records of
 * all 16 courses in order and write the checksums. */
RecompReturn SaveFilesCheck(CpuState *cpu) {
    enum { FILE_NUMBER = 0xba, FILE_WORD = 0xb6 };
    StzDp(cpu, 0xc310, FILE_NUMBER);
    do {
        /* A file is empty, or its course is below 16 and its checksum is right. */
        LdaDp(cpu, 0xc312, FILE_NUMBER);
        AslA(cpu, 0xc314);
        StaDp(cpu, 0xc315, FILE_WORD);
        Tax(cpu, 0xc317);
        LdaLongX(cpu, 0xc318, SAVED_COURSE);
        CmpImm(cpu, 0xc31c, NO_FILE);
        if (!Beq(cpu, 0xc31f)) {
            CmpImm(cpu, 0xc321, COURSES);
            if (Bcs(cpu, 0xc324)) goto erase;
            Tax(cpu, 0xc326);
            if (Bmi(cpu, 0xc327)) goto erase;
            LdaDp(cpu, 0xc329, FILE_NUMBER);
            GUEST_CALL(JslBody(cpu, 0xc32b, SaveChecksum));
            LdxDp(cpu, 0xc32f, FILE_WORD);
            CmpLongX(cpu, 0xc331, SAVED_CHECKSUM);
            if (Bne(cpu, 0xc335)) goto erase;
            Bra(cpu, 0xc337);
        } else {
        erase:
            /* Empty or damaged. */
            LdaDp(cpu, 0xc339, FILE_NUMBER);
            GUEST_CALL(JslBody(cpu, 0xc33b, SaveFileErase));
        }
        IncDp(cpu, 0xc33f, FILE_NUMBER);
        LdaDp(cpu, 0xc341, FILE_NUMBER);
        CmpImm(cpu, 0xc343, FILES);
    } while (Bne(cpu, 0xc346));
    /* Count the files, and those that have reached the second set of courses. Nothing in
     * this bank reads the second number. */
    GUEST_CALL(JslBody(cpu, 0xc348, SaveFilesCount));
    LdyImm(cpu, 0xc34c, 0);
    LdxImm(cpu, 0xc34f, 8);
    do {
        LdaLongX(cpu, 0xc352, SAVED_COURSE);
        CmpImm(cpu, 0xc356, EXTRA_FIRST_COURSE);
        if (!Bcc(cpu, 0xc359)) Iny(cpu, 0xc35b);
        Dex(cpu, 0xc35c);
        Dex(cpu, 0xc35d);
    } while (Bpl(cpu, 0xc35e));
    Tya(cpu, 0xc360);
    StaLong(cpu, 0xc361, FAR_FILE_COUNT);
    JmpLong(cpu, 0xc365, BANK_OF(SaveFilesCheck));
    /* Order the records of all courses, then write the checksums of all files. */
    LdaImm(cpu, 0xc895, 0);
    do {
        Pha(cpu, 0xc898);
        GUEST_CALL(JslBody(cpu, 0xc899, RecordsSortCourse));
        Pla(cpu, 0xc89d);
        IncA(cpu, 0xc89e);
        CmpImm(cpu, 0xc89f, COURSES);
    } while (Bcc(cpu, 0xc8a2));
    return JmlBody(cpu, 0xc8a4, SaveChecksumsWrite);
}

/* $81:C369: Count the files in use and number them again by age. Without any file, reset
 * everything that files share. */
RecompReturn SaveFilesCount(CpuState *cpu) {
    enum { FILE_NUMBER = 0xba, COUNT = 0xb0 };
    StzDp(cpu, 0xc369, FILE_NUMBER);
    StzDp(cpu, 0xc36b, COUNT);
    do {
        /* Count the files that are not empty. */
        LdaDp(cpu, 0xc36d, FILE_NUMBER);
        LdaWordTable(cpu, 0xc36f, SAVED_COURSE);
        CmpImm(cpu, 0xc375, NO_FILE);
        if (!Beq(cpu, 0xc378)) IncDp(cpu, 0xc37a, COUNT);
        IncDp(cpu, 0xc37c, FILE_NUMBER);
        LdaDp(cpu, 0xc37e, FILE_NUMBER);
        CmpImm(cpu, 0xc380, FILES);
    } while (Bcc(cpu, 0xc383));
    LdaDp(cpu, 0xc385, COUNT);
    /* None at all: start with clean shared data. */
    StaLong(cpu, 0xc387, FILE_COUNT);
    if (!Bne(cpu, 0xc38b)) {
        GUEST_CALL(JsrBody(cpu, 0xc38d, SaveSharedReset));
    }
    GUEST_CALL(JsrBody(cpu, 0xc390, SaveFilesRenumber));
    return Rtl(cpu, 0xc393);
}

/* $81:C436: No files left: clear the ages, the block at $70:1938, whose use is unknown, and
 * all 400 records. */
static RecompReturn SaveSharedReset(CpuState *cpu) {
    /* Counts and ages. */
    LdaImm(cpu, 0xc436, 0);
    StaLong(cpu, 0xc439, FAR_FILE_COUNT);
    LdaImm(cpu, 0xc43d, 1);
    StaLong(cpu, 0xc440, NEXT_AGE);
    LdyImm(cpu, 0xc444, FILES);
    LdxImm(cpu, 0xc447, 0);
    LdaImm(cpu, 0xc44a, 0);
    do {
        /* No file has an age. */
        StaLongX(cpu, 0xc44d, SAVED_AGE);
        Inx(cpu, 0xc451);
        Inx(cpu, 0xc452);
        Dey(cpu, 0xc453);
    } while (Bne(cpu, 0xc454));
    LdyImm(cpu, 0xc456, 0x10);
    LdxImm(cpu, 0xc459, 0);
    LdaImm(cpu, 0xc45c, 0);
    do {
        /* The unknown block. */
        StaLongX(cpu, 0xc45f, CLEARED_BLOCK);
        Inx(cpu, 0xc463);
        Inx(cpu, 0xc464);
        Dey(cpu, 0xc465);
    } while (Bne(cpu, 0xc466));
    LdxImm(cpu, 0xc468, 0);
    LdyImm(cpu, 0xc46b, ALL_SAVED_RECORD_WORDS);
    LdaImm(cpu, 0xc46e, NO_RECORD);
    do {
        /* All records of all courses are empty. */
        StaLongX(cpu, 0xc471, SAVED_RECORD_MEMBER);
        Inx(cpu, 0xc475);
        Inx(cpu, 0xc476);
        Dey(cpu, 0xc477);
    } while (Bne(cpu, 0xc478));
    return Rts(cpu, 0xc47a);
}

/* $81:C47B: Write the checksums of all five files. */
static RecompReturn SaveChecksumsWrite(CpuState *cpu) {
    LdaImm(cpu, 0xc47b, 0);
    Tax(cpu, 0xc47e);
    do {
        Pha(cpu, 0xc47f);
        Phx(cpu, 0xc480);
        GUEST_CALL(JslBody(cpu, 0xc481, SaveChecksum));
        Plx(cpu, 0xc485);
        StaLongX(cpu, 0xc486, SAVED_CHECKSUM);
        Pla(cpu, 0xc48a);
        Inx(cpu, 0xc48b);
        Inx(cpu, 0xc48c);
        IncA(cpu, 0xc48d);
        CmpImm(cpu, 0xc48e, FILES);
    } while (Bcc(cpu, 0xc491));
    return Rtl(cpu, 0xc493);
}

/* $81:C494: Erase each file whose checksum is wrong. */
RecompReturn SaveChecksumsTest(CpuState *cpu) {
    LdaImm(cpu, 0xc494, 0);
    Tax(cpu, 0xc497);
    do {
        Pha(cpu, 0xc498);
        Phx(cpu, 0xc499);
        GUEST_CALL(JslBody(cpu, 0xc49a, SaveChecksum));
        Plx(cpu, 0xc49e);
        CmpLongX(cpu, 0xc49f, SAVED_CHECKSUM);
        if (!Beq(cpu, 0xc4a3)) {
            /* The sum is wrong. */
            Pla(cpu, 0xc4a5);
            Pha(cpu, 0xc4a6);
            Phx(cpu, 0xc4a7);
            GUEST_CALL(JslBody(cpu, 0xc4a8, SaveFileErase));
            Plx(cpu, 0xc4ac);
        }
        Pla(cpu, 0xc4ad);
        Inx(cpu, 0xc4ae);
        Inx(cpu, 0xc4af);
        IncA(cpu, 0xc4b0);
        CmpImm(cpu, 0xc4b1, FILES);
    } while (Bcc(cpu, 0xc4b4));
    return Rtl(cpu, 0xc4b6);
}

/* $81:C4B7: A = file. Return in A the sum of its 32 course words, flags, course and records,
 * plus $1357. */
RecompReturn SaveChecksum(CpuState *cpu) {
    enum { FILE_NUMBER = 0xb8, SUM = 0xb0 };
    /* The 32 words with plays and medals, 64 bytes per file. */
    StaDp(cpu, 0xc4b7, FILE_NUMBER);
    Xba(cpu, 0xc4b9);
    LsrA(cpu, 0xc4ba);
    LsrA(cpu, 0xc4bb);
    Tax(cpu, 0xc4bc);
    LdyImm(cpu, 0xc4bd, 0x20);
    LdaImm(cpu, 0xc4c0, 0);
    do {
        AddLongX(cpu, 0xc4c3, SAVED_PLAYS);
        Inx(cpu, 0xc4c8);
        Inx(cpu, 0xc4c9);
        Dey(cpu, 0xc4ca);
    } while (Bne(cpu, 0xc4cb));
    /* Flags and course. */
    StaDp(cpu, 0xc4cd, SUM);
    LdaDp(cpu, 0xc4cf, FILE_NUMBER);
    LdaWordTable(cpu, 0xc4d1, SAVED_FLAGS);
    AddDp(cpu, 0xc4d7, SUM);
    StaDp(cpu, 0xc4da, SUM);
    LdaLongX(cpu, 0xc4dc, SAVED_COURSE);
    AddDp(cpu, 0xc4e0, SUM);
    StaDp(cpu, 0xc4e3, SUM);
    /* Every record that this file owns, seven words each. */
    LdxImm(cpu, 0xc4e5, 0);
    LdyImm(cpu, 0xc4e8, ALL_SAVED_RECORDS);
    do {
        LdaLongX(cpu, 0xc4eb, SAVED_RECORD_MEMBER);
        AndImm(cpu, 0xc4ef, 0xff);
        CmpDp(cpu, 0xc4f2, FILE_NUMBER);
        if (!Bne(cpu, 0xc4f4)) {
            LdaLongX(cpu, 0xc4f6, SAVED_RECORD_MEMBER);
            for (unsigned i = 0; i < 6; ++i)
                AddLongX(cpu, (uint16_t)(0xc4fa + 5 * i),
                         (uint32_t)(SAVED_RECORD_MEMBER + 2 + 2 * i));
            AddDp(cpu, 0xc518, SUM);
            StaDp(cpu, 0xc51b, SUM);
        }
        Txa(cpu, 0xc51d);
        AddImm(cpu, 0xc51e, RECORD_BYTES);
        Tax(cpu, 0xc522);
        Dey(cpu, 0xc523);
    } while (Bne(cpu, 0xc524));
    LdaDp(cpu, 0xc526, SUM);
    AddImm(cpu, 0xc528, CHECKSUM_START);
    return Rtl(cpu, 0xc52c);
}

/* $81:C52D: The file in use starts the current course: add one to its times played, at most
 * 999, and correct the checksum. */
RecompReturn SaveCountPlay(CpuState *cpu) {
    enum { FILE_ENTRIES = 0xb0 };
    /* The entry of the course in the file. */
    LdaAbs(cpu, 0xc52d, SAVE_MEMBER);
    AndImm(cpu, 0xc530, 0xff);
    Xba(cpu, 0xc533);
    LsrA(cpu, 0xc534);
    LsrA(cpu, 0xc535);
    StaDp(cpu, 0xc536, FILE_ENTRIES);
    LdaAbs(cpu, 0xc538, COURSE);
    AslA(cpu, 0xc53b);
    AslA(cpu, 0xc53c);
    AddDp(cpu, 0xc53d, FILE_ENTRIES);
    Tax(cpu, 0xc540);
    /* One more, up to 999. */
    LdaLongX(cpu, 0xc541, SAVED_PLAYS);
    IncA(cpu, 0xc545);
    CmpImm(cpu, 0xc546, MOST_PLAYS);
    if (!Bcs(cpu, 0xc549)) StaLongX(cpu, 0xc54b, SAVED_PLAYS);
    /* The new checksum. */
    LdaAbs(cpu, 0xc54f, SAVE_MEMBER);
    GUEST_CALL(JslBody(cpu, 0xc552, SaveChecksum));
    Tay(cpu, 0xc556);
    LdaAbs(cpu, 0xc557, SAVE_MEMBER);
    AslA(cpu, 0xc55a);
    Tax(cpu, 0xc55b);
    Tya(cpu, 0xc55c);
    StaLongX(cpu, 0xc55d, SAVED_CHECKSUM);
    return Rtl(cpu, 0xc561);
}

/* $81:C562: A = file. Mark it empty and clear its flags, courses, records and picture. The
 * checksum, the count and the order of the records are left to the caller. */
RecompReturn SaveFileErase(CpuState *cpu) {
    enum { FILE_NUMBER = 0xb8 };
    /* Empty, no flags. */
    StaDp(cpu, 0xc562, FILE_NUMBER);
    AslA(cpu, 0xc564);
    Tax(cpu, 0xc565);
    LdaImm(cpu, 0xc566, NO_FILE);
    StaLongX(cpu, 0xc569, SAVED_COURSE);
    LdaImm(cpu, 0xc56d, 0);
    StaLongX(cpu, 0xc570, SAVED_FLAGS);
    /* Plays and medals. */
    Phx(cpu, 0xc574);
    Txa(cpu, 0xc575);
    for (unsigned i = 0; i < 5; ++i)
        AslA(cpu, (uint16_t)(0xc576 + i));
    Tax(cpu, 0xc57b);
    LdyImm(cpu, 0xc57c, 0x20);
    LdaImm(cpu, 0xc57f, 0);
    do {
        StaLongX(cpu, 0xc582, SAVED_PLAYS);
        Inx(cpu, 0xc586);
        Inx(cpu, 0xc587);
        Dey(cpu, 0xc588);
    } while (Bne(cpu, 0xc589));
    /* Its records on all courses become empty. */
    LdxImm(cpu, 0xc58b, 0);
    LdyImm(cpu, 0xc58e, ALL_SAVED_RECORDS);
    do {
        LdaLongX(cpu, 0xc591, SAVED_RECORD_MEMBER);
        AndImm(cpu, 0xc595, 0xff);
        CmpDp(cpu, 0xc598, FILE_NUMBER);
        if (!Bne(cpu, 0xc59a)) {
            LdaImm(cpu, 0xc59c, NO_RECORD);
            for (unsigned i = 0; i < 7; ++i)
                StaLongX(cpu, (uint16_t)(0xc59f + 4 * i), (uint32_t)(SAVED_RECORD_MEMBER + 2 * i));
        }
        Txa(cpu, 0xc5bb);
        AddImm(cpu, 0xc5bc, RECORD_BYTES);
        Tax(cpu, 0xc5c0);
        Dey(cpu, 0xc5c1);
    } while (Bne(cpu, 0xc5c2));
    /* The picture, $60 bytes. */
    Plx(cpu, 0xc5c4);
    LdaLongX(cpu, 0xc5c5, PICTURE_OFFSETS);
    Tax(cpu, 0xc5c9);
    LdyImm(cpu, 0xc5ca, 0x30);
    LdaImm(cpu, 0xc5cd, 0);
    do {
        StaLongX(cpu, 0xc5d0, SAVED_PICTURE);
        Inx(cpu, 0xc5d4);
        Inx(cpu, 0xc5d5);
        Dey(cpu, 0xc5d6);
    } while (Bne(cpu, 0xc5d7));
    return Rtl(cpu, 0xc5d9);
}

/* $81:C5DA: Sort the files by age and give those in use the ages 1, 2 and so on. The next
 * free age is stored too. */
static RecompReturn SaveFilesRenumber(CpuState *cpu) {
    enum { AGES = 0x00, AGE_FILES = 0x20, SWAPPED = 0xb6, PLACE = 0xbc, OTHER_PLACE = 0xbe,
           AGE = 0xbc };
    /* The ages, and the files they belong to, as word offsets. */
    LdxImm(cpu, 0xc5da, 0);
    do {
        LdaLongX(cpu, 0xc5dd, SAVED_AGE);
        StaDpX(cpu, 0xc5e1, AGES);
        Txy(cpu, 0xc5e3);
        StyDpX(cpu, 0xc5e4, AGE_FILES);
        Inx(cpu, 0xc5e6);
        Inx(cpu, 0xc5e7);
        CpxImm(cpu, 0xc5e8, 0xa);
    } while (Bne(cpu, 0xc5eb));
    StzDp(cpu, 0xc5ed, PLACE);
    do {
        /* Exchange sort, the oldest first. */
        LdaDp(cpu, 0xc5ef, PLACE);
        IncA(cpu, 0xc5f1);
        IncA(cpu, 0xc5f2);
        StaDp(cpu, 0xc5f3, OTHER_PLACE);
        do {
            LdxDp(cpu, 0xc5f5, PLACE);
            LdyDp(cpu, 0xc5f7, OTHER_PLACE);
            LdaAbsX(cpu, 0xc5f9, DIRECT_PAGE + AGES);
            CmpAbsY(cpu, 0xc5fc, DIRECT_PAGE + AGES);
            if (!Bcc(cpu, 0xc5ff)) {
                StaDp(cpu, 0xc601, SWAPPED);
                LdaAbsY(cpu, 0xc603, DIRECT_PAGE + AGES);
                StaAbsX(cpu, 0xc606, DIRECT_PAGE + AGES);
                LdaDp(cpu, 0xc609, SWAPPED);
                StaAbsY(cpu, 0xc60b, DIRECT_PAGE + AGES);
                LdaAbsX(cpu, 0xc60e, DIRECT_PAGE + AGE_FILES);
                StaDp(cpu, 0xc611, SWAPPED);
                LdaAbsY(cpu, 0xc613, DIRECT_PAGE + AGE_FILES);
                StaAbsX(cpu, 0xc616, DIRECT_PAGE + AGE_FILES);
                LdaDp(cpu, 0xc619, SWAPPED);
                StaAbsY(cpu, 0xc61b, DIRECT_PAGE + AGE_FILES);
            }
            LdaDp(cpu, 0xc61e, OTHER_PLACE);
            IncA(cpu, 0xc620);
            IncA(cpu, 0xc621);
            StaDp(cpu, 0xc622, OTHER_PLACE);
            CmpImm(cpu, 0xc624, 0xa);
        } while (Bcc(cpu, 0xc627));
        LdaDp(cpu, 0xc629, PLACE);
        IncA(cpu, 0xc62b);
        IncA(cpu, 0xc62c);
        StaDp(cpu, 0xc62d, PLACE);
        CmpImm(cpu, 0xc62f, 8);
    } while (Bcc(cpu, 0xc632));
    /* New ages in that order, without the empty files. */
    StzDp(cpu, 0xc634, AGE);
    LdyImm(cpu, 0xc636, 0);
    do {
        LdxDpY(cpu, 0xc639, AGE_FILES);
        LdaLongX(cpu, 0xc63b, SAVED_COURSE);
        CmpImm(cpu, 0xc63f, NO_FILE);
        if (!Beq(cpu, 0xc642)) {
            IncDp(cpu, 0xc644, AGE);
            LdaDp(cpu, 0xc646, AGE);
            StaLongX(cpu, 0xc648, SAVED_AGE);
        }
        Iny(cpu, 0xc64c);
        Iny(cpu, 0xc64d);
        CpyImm(cpu, 0xc64e, 0xa);
    } while (Bne(cpu, 0xc651));
    /* The next file gets the age behind the last. */
    LdaDp(cpu, 0xc653, AGE);
    IncA(cpu, 0xc655);
    StaLong(cpu, 0xc656, NEXT_AGE);
    return Rts(cpu, 0xc65a);
}

/* $81:C65B: After the last hole of a course with one player: store a better medal, open the
 * next course, and enter the score in the records. COURSE_NEWS tells the following screens
 * what is new. Nothing happens with two players or after another hole. */
RecompReturn SaveCourseFinished(CpuState *cpu) {
    enum { TOTAL = 0xb0, MEDAL = 0xb6 };
    LdaAbs(cpu, 0xc65b, TWO_PLAYER);
    if (!Bne(cpu, 0xc65e)) {
        LdaAbs(cpu, 0xc660, ON_LAST_HOLE);
        if (Bne(cpu, 0xc663)) goto course_finished;
    }
    return Rtl(cpu, 0xc665);
course_finished:
    /* The unlock words of this file alone, to compare them later. */
    GUEST_CALL(JslBody(cpu, 0xc666, UnlocksOfFileInUse));
    StzAbs(cpu, 0xc66a, COURSE_NEWS);
    LdxImm(cpu, 0xc66d, 0);
    StzDp(cpu, 0xc670, TOTAL);
    do {
        /* Total of the eight holes, 99 strokes at most for each. */
        LdaAbsX(cpu, 0xc672, SCORES);
        CmpImm(cpu, 0xc675, STROKES_TOO_MANY);
        if (!Bcc(cpu, 0xc678)) LdaImm(cpu, 0xc67a, MOST_STROKES);
        StaAbsX(cpu, 0xc67d, SCORES);
        AddDp(cpu, 0xc680, TOTAL);
        StaDp(cpu, 0xc683, TOTAL);
        Inx(cpu, 0xc685);
        Inx(cpu, 0xc686);
        CpxImm(cpu, 0xc687, 0x10);
    } while (Bcc(cpu, 0xc68a));
    /* A better medal than the saved one replaces it. */
    LdaDp(cpu, 0xc68c, TOTAL);
    StaAbs(cpu, 0xc68e, TOTAL_SCORE);
    GUEST_CALL(JslBody(cpu, 0xc691, MedalForTotal));
    StaDp(cpu, 0xc695, MEDAL);
    GUEST_CALL(JslBody(cpu, 0xc697, SavedMedalLoad));
    CmpDp(cpu, 0xc69b, MEDAL);
    if (!Bcs(cpu, 0xc69d)) {
        SetAbs(cpu, 0xc69f, COURSE_NEWS, NEWS_MEDAL);
        LdaLongX(cpu, 0xc6a5, SAVED_MEDAL);
        AndImm(cpu, 0xc6a9, 0xfffc);
        OraDp(cpu, 0xc6ac, MEDAL);
        StaLongX(cpu, 0xc6ae, SAVED_MEDAL);
        LdaDp(cpu, 0xc6b2, MEDAL);
        StaAbs(cpu, 0xc6b4, MEDAL_KIND);
    }
    /* Only the farthest course opens the next. */
    LdaAbs(cpu, 0xc6b7, SAVE_MEMBER);
    LdaWordTable(cpu, 0xc6ba, SAVED_COURSE);
    CmpAbs(cpu, 0xc6c0, COURSE);
    if (!Bne(cpu, 0xc6c3)) {
        /* The last extra course: the first time, mark the extra set as finished. */
        IncA(cpu, 0xc6c5);
        CmpImm(cpu, 0xc6c6, COURSES);
        if (!Bcc(cpu, 0xc6c9)) {
            LdaLongX(cpu, 0xc6cb, SAVED_FLAGS);
            AndImm(cpu, 0xc6cf, FLAG_EXTRA_FINISHED);
            if (!Bne(cpu, 0xc6d2)) {
                LdaLongX(cpu, 0xc6d4, SAVED_FLAGS);
                OraImm(cpu, 0xc6d8, FLAG_EXTRA_FINISHED);
                StaLongX(cpu, 0xc6db, SAVED_FLAGS);
                LdaAbs(cpu, 0xc6df, COURSE_NEWS);
                OraImm(cpu, 0xc6e2, NEWS_FINISHED);
                StaAbs(cpu, 0xc6e5, COURSE_NEWS);
                Bra(cpu, 0xc6e8);
            }
        } else {
            /* The eighth course finishes the first set, and the ninth opens. */
            CmpImm(cpu, 0xc6ea, EXTRA_FIRST_COURSE);
            if (!Bne(cpu, 0xc6ed)) {
                Tay(cpu, 0xc6ef);
                LdaLongX(cpu, 0xc6f0, SAVED_FLAGS);
                AndImm(cpu, 0xc6f4, FLAG_SET_FINISHED);
                if (!Bne(cpu, 0xc6f7)) {
                    Tya(cpu, 0xc6f9);
                    StaLongX(cpu, 0xc6fa, SAVED_COURSE);
                    LdaLongX(cpu, 0xc6fe, SAVED_FLAGS);
                    OraImm(cpu, 0xc702, FLAG_SET_FINISHED);
                    StaLongX(cpu, 0xc705, SAVED_FLAGS);
                    LdaAbs(cpu, 0xc709, COURSE_NEWS);
                    OraImm(cpu, 0xc70c, NEWS_FINISHED);
                    StaAbs(cpu, 0xc70f, COURSE_NEWS);
                    Bra(cpu, 0xc712);
                }
            } else {
                /* Any other course opens the next. */
                StaLongX(cpu, 0xc714, SAVED_COURSE);
                LdaAbs(cpu, 0xc718, COURSE_NEWS);
                OraImm(cpu, 0xc71b, NEWS_COURSE);
                StaAbs(cpu, 0xc71e, COURSE_NEWS);
            }
        }
    }
    /* Enter the score in the records. */
    GUEST_CALL(JslBody(cpu, 0xc721, RecordEnter));
    if (!Bcc(cpu, 0xc725)) {
        LdaAbs(cpu, 0xc727, COURSE_NEWS);
        OraImm(cpu, 0xc72a, NEWS_RECORD);
        StaAbs(cpu, 0xc72d, COURSE_NEWS);
    }
    /* Everything changed: write the checksums. */
    GUEST_CALL(JslBody(cpu, 0xc730, SaveChecksumsWrite));
    return Rtl(cpu, 0xc734);
}

/* $81:C775: A = strokes of the current course. Return in A the medal, 0-3: how many of the
 * course's limits the total does not exceed. */
static RecompReturn MedalForTotal(CpuState *cpu) {
    enum { TOTAL = 0xb0 };
    StaDp(cpu, 0xc775, TOTAL);
    /* Three falling limits per course and a zero. */
    LdaAbs(cpu, 0xc777, COURSE);
    AslA(cpu, 0xc77a);
    AslA(cpu, 0xc77b);
    Tax(cpu, 0xc77c);
    LdyImm(cpu, 0xc77d, 0);
    for (;;) {
        LdaLongX(cpu, 0xc780, MEDAL_LIMITS);
        AndImm(cpu, 0xc784, 0xff);
        if (Beq(cpu, 0xc787)) break;
        CmpDp(cpu, 0xc789, TOTAL);
        if (Bcc(cpu, 0xc78b)) break;
        Iny(cpu, 0xc78d);
        Inx(cpu, 0xc78e);
        Bra(cpu, 0xc78f);
    }
    Tya(cpu, 0xc791);
    return Rtl(cpu, 0xc792);
}

/* $81:C793: Return in A the medal of the file in use for the current course, and in X the
 * offset of its course entry. MEDAL_KIND gets the medal too. */
static RecompReturn SavedMedalLoad(CpuState *cpu) {
    enum { FILE_ENTRIES = 0xb0 };
    /* 64 bytes per file, 4 per course. */
    LdaAbs(cpu, 0xc793, SAVE_MEMBER);
    Xba(cpu, 0xc796);
    LsrA(cpu, 0xc797);
    LsrA(cpu, 0xc798);
    StaDp(cpu, 0xc799, FILE_ENTRIES);
    LdaAbs(cpu, 0xc79b, COURSE);
    AslA(cpu, 0xc79e);
    AslA(cpu, 0xc79f);
    AddDp(cpu, 0xc7a0, FILE_ENTRIES);
    Tax(cpu, 0xc7a3);
    LdaLongX(cpu, 0xc7a4, SAVED_MEDAL);
    AndImm(cpu, 0xc7a8, 3);
    StaAbs(cpu, 0xc7ab, MEDAL_KIND);
    return Rtl(cpu, 0xc7ae);
}

/* $81:C7AF: Set the unlock words for the mode menu: a word is set if any of the five files
 * earns it. */
RecompReturn RebuildUnlocks(CpuState *cpu) {
    enum { UNLOCKS = 0x00 };
    /* UNLOCKS, six words, collects the words of all files. */
    LdxImm(cpu, 0xc7af, 0xa);
    LdaImm(cpu, 0xc7b2, 0);
    do {
        StaDpX(cpu, 0xc7b5, UNLOCKS);
        StaAbsX(cpu, 0xc7b7, TWO_PLAYER_EXTRA_UNLOCKED);
        Dex(cpu, 0xc7ba);
        Dex(cpu, 0xc7bb);
    } while (Bpl(cpu, 0xc7bc));
    LdaImm(cpu, 0xc7be, 4);
    do {
        /* Each file from the last to the first. */
        Pha(cpu, 0xc7c1);
        GUEST_CALL(JslBody(cpu, 0xc7c2, UnlocksOfFile));
        LdxImm(cpu, 0xc7c6, 0xa);
        do {
            LdaAbsX(cpu, 0xc7c9, TWO_PLAYER_EXTRA_UNLOCKED);
            OraDpX(cpu, 0xc7cc, UNLOCKS);
            StaDpX(cpu, 0xc7ce, UNLOCKS);
            Dex(cpu, 0xc7d0);
            Dex(cpu, 0xc7d1);
        } while (Bpl(cpu, 0xc7d2));
        Pla(cpu, 0xc7d4);
        DecA(cpu, 0xc7d5);
    } while (Bpl(cpu, 0xc7d6));
    /* Hand out the result. */
    LdxImm(cpu, 0xc7d8, 0xa);
    do {
        LdaDpX(cpu, 0xc7db, UNLOCKS);
        StaAbsX(cpu, 0xc7dd, TWO_PLAYER_EXTRA_UNLOCKED);
        Dex(cpu, 0xc7e0);
        Dex(cpu, 0xc7e1);
    } while (Bpl(cpu, 0xc7e2));
    return Rtl(cpu, 0xc7e4);
}

/* $81:C7E5: Set the unlock words from the medals of the file in use alone. */
RecompReturn UnlocksOfFileInUse(CpuState *cpu) {
    LdaAbs(cpu, 0xc7e5, SAVE_MEMBER);
    return UnlocksOfFile(cpu);
}

/* $81:C7E8: A = file. Set the three unlock words of each set of eight courses: every course
 * has at least medal 1, 2, or 3. */
static RecompReturn UnlocksOfFile(CpuState *cpu) {
    Xba(cpu, 0xc7e8);
    LsrA(cpu, 0xc7e9);
    LsrA(cpu, 0xc7ea);
    Tax(cpu, 0xc7eb);
    /* All six are set until a course disproves it. */
    SetAbs(cpu, 0xc7ec, TWO_PLAYER_EXTRA_UNLOCKED, 1);
    for (unsigned i = 0; i < 5; ++i)
        StaAbs(cpu, (uint16_t)(0xc7f2 + 3 * i), (uint16_t)(ONE_PLAYER_EXTRA_UNLOCKED + 2 * i));
    /* The first eight courses decide the first three words. */
    LdyImm(cpu, 0xc801, 8);
    do {
        LdaLongX(cpu, 0xc804, SAVED_MEDAL);
        AndImm(cpu, 0xc808, 3);
        CmpImm(cpu, 0xc80b, 3);
        if (!Bcs(cpu, 0xc80e)) {
            StzAbs(cpu, 0xc810, MAP_SELECT_UNLOCKED);
            CmpImm(cpu, 0xc813, 2);
            if (!Bcs(cpu, 0xc816)) {
                StzAbs(cpu, 0xc818, ONE_PLAYER_EXTRA_UNLOCKED);
                CmpImm(cpu, 0xc81b, 1);
                if (!Bcs(cpu, 0xc81e)) StzAbs(cpu, 0xc820, TWO_PLAYER_EXTRA_UNLOCKED);
            }
        }
        for (unsigned i = 0; i < 4; ++i)
            Inx(cpu, (uint16_t)(0xc823 + i));
        Dey(cpu, 0xc827);
    } while (Bne(cpu, 0xc828));
    /* The extra courses decide the other three. */
    LdyImm(cpu, 0xc82a, 8);
    do {
        LdaLongX(cpu, 0xc82d, SAVED_MEDAL);
        AndImm(cpu, 0xc831, 3);
        CmpImm(cpu, 0xc834, 3);
        if (!Bcs(cpu, 0xc837)) {
            StzAbs(cpu, 0xc839, MAP_SELECT_EXTRA_UNLOCKED);
            CmpImm(cpu, 0xc83c, 2);
            if (!Bcs(cpu, 0xc83f)) {
                StzAbs(cpu, 0xc841, DANCE_SELECT_UNLOCKED);
                CmpImm(cpu, 0xc844, 1);
                if (!Bcs(cpu, 0xc847)) StzAbs(cpu, 0xc849, SOUND_TEST_UNLOCKED);
            }
        }
        for (unsigned i = 0; i < 4; ++i)
            Inx(cpu, (uint16_t)(0xc84c + i));
        Dey(cpu, 0xc850);
    } while (Bne(cpu, 0xc851));
    return Rtl(cpu, 0xc853);
}

/* $81:C8A8: Put the records of the eight courses of the set in use in order again, then
 * write the checksums. This changes COURSE. */
RecompReturn RecordsSortSet(CpuState *cpu) {
    /* The first course of the set. */
    LdaImm(cpu, 0xc8a8, 0);
    LdyAbs(cpu, 0xc8ab, EXTRA_COURSES);
    if (!Beq(cpu, 0xc8ae)) LdaImm(cpu, 0xc8b0, EXTRA_FIRST_COURSE);
    LdyImm(cpu, 0xc8b3, 8);
    do {
        Phy(cpu, 0xc8b6);
        Pha(cpu, 0xc8b7);
        GUEST_CALL(JslBody(cpu, 0xc8b8, RecordsSortCourse));
        Pla(cpu, 0xc8bc);
        IncA(cpu, 0xc8bd);
        Ply(cpu, 0xc8be);
        Dey(cpu, 0xc8bf);
    } while (Bne(cpu, 0xc8c0));
    return JmlBody(cpu, 0xc8c2, SaveChecksumsWrite);
}

/* $81:C8C6: Compare the finished course with the last of the 25 saved records. If the total
 * is lower, or equal after fewer plays, replace it and sort. Return carry set if it was
 * entered. */
static RecompReturn RecordEnter(CpuState *cpu) {
    enum { TOTAL = 0xb0, SAVED = 0xbc, SAVED_BANK = 0xbe, FILE_ENTRIES = 0xb0 };
    /* Build the record in the last place of the buffer: owner, strokes per hole and their
     * sum. */
    LdaAbs(cpu, 0xc8c6, SAVE_MEMBER);
    LdyImm(cpu, 0xc8c9, LAST_RECORD);
    StaAbsY(cpu, 0xc8cc, RECORD_BUFFER);
    LdxImm(cpu, 0xc8cf, 0);
    StzDp(cpu, 0xc8d2, TOTAL);
    do {
        LdaAbsX(cpu, 0xc8d4, SCORES);
        CmpImm(cpu, 0xc8d7, STROKES_TOO_MANY);
        if (!Bcc(cpu, 0xc8da)) LdaImm(cpu, 0xc8dc, MOST_STROKES);
        StaAbsY(cpu, 0xc8df, RECORD_BUFFER_STROKES);
        AddDp(cpu, 0xc8e2, TOTAL);
        StaDp(cpu, 0xc8e5, TOTAL);
        Iny(cpu, 0xc8e7);
        Inx(cpu, 0xc8e8);
        Inx(cpu, 0xc8e9);
        CpxImm(cpu, 0xc8ea, 0x10);
    } while (Bcc(cpu, 0xc8ed));
    /* Total and times played. */
    LdyImm(cpu, 0xc8ef, LAST_RECORD);
    LdaDp(cpu, 0xc8f2, TOTAL);
    StaAbsY(cpu, 0xc8f4, RECORD_BUFFER_TOTAL);
    LdaAbs(cpu, 0xc8f7, SAVE_MEMBER);
    AndImm(cpu, 0xc8fa, 0xff);
    Xba(cpu, 0xc8fd);
    LsrA(cpu, 0xc8fe);
    LsrA(cpu, 0xc8ff);
    StaDp(cpu, 0xc900, FILE_ENTRIES);
    LdaAbs(cpu, 0xc902, COURSE);
    AndImm(cpu, 0xc905, 0xf);
    AslA(cpu, 0xc908);
    AslA(cpu, 0xc909);
    AddDp(cpu, 0xc90a, FILE_ENTRIES);
    Tax(cpu, 0xc90d);
    LdaLongX(cpu, 0xc90e, SAVED_PLAYS);
    StaAbsY(cpu, 0xc912, RECORD_BUFFER_PLAYS);
    /* Behind all others with the same result. */
    Sep(cpu, 0xc915, 0x20);
    LdaImm(cpu, 0xc917, SAVED_RECORDS);
    StaAbsY(cpu, 0xc919, RECORD_BUFFER_PLACE);
    Rep(cpu, 0xc91c, 0x20);
    /* Compare with the last saved record: total first, then times played. */
    LdxAbs(cpu, 0xc91e, COURSE_WORD);
    LdaLongX(cpu, 0xc921, COURSE_RECORD_OFFSETS);
    AddImm(cpu, 0xc925, (uint16_t)SAVED_RECORD_MEMBER);
    StaDp(cpu, 0xc929, SAVED);
    SetDp(cpu, 0xc92b, SAVED_BANK, SAVE_MEMORY >> 16);
    LdyImm(cpu, 0xc930, LAST_RECORD + 1);
    LdaAbsY(cpu, 0xc933, RECORD_BUFFER);
    CmpDpLongY(cpu, 0xc936, SAVED);
    if (!Bcc(cpu, 0xc938)) {
        if (!Bne(cpu, 0xc93a)) {
            LdyImm(cpu, 0xc93c, LAST_RECORD + 3);
            LdaAbsY(cpu, 0xc93f, RECORD_BUFFER);
            CmpDpLongY(cpu, 0xc942, SAVED);
            if (Bcc(cpu, 0xc944)) goto enter;
        }
        /* Not good enough. */
        Clc(cpu, 0xc946);
        return Rtl(cpu, 0xc947);
    }
enter:
    /* Load the other 24 and sort them. */
    LdxAbs(cpu, 0xc948, COURSE_WORD);
    LdaLongX(cpu, 0xc94b, COURSE_RECORD_OFFSETS);
    StaDp(cpu, 0xc94f, RECORDS_OFFSET);
    AddImm(cpu, 0xc951, (uint16_t)SAVED_RECORD_MEMBER);
    Tax(cpu, 0xc955);
    LdyImm(cpu, 0xc956, RECORD_BUFFER);
    LdaImm(cpu, 0xc959, LAST_RECORD - 1);
    Mvn(cpu, 0xc95c, 0x70, 0x7e);
    Bra(cpu, 0xc95f);
    return RecordsSort(cpu);
}

/* $81:C961: A = course, which also becomes COURSE. Load its 25 saved records and sort them. */
static RecompReturn RecordsSortCourse(CpuState *cpu) {
    StaAbs(cpu, 0xc961, COURSE);
    AslA(cpu, 0xc964);
    StaAbs(cpu, 0xc965, COURSE_WORD);
    /* All 25 saved records of the course. */
    LdxAbs(cpu, 0xc968, COURSE_WORD);
    LdaLongX(cpu, 0xc96b, COURSE_RECORD_OFFSETS);
    StaDp(cpu, 0xc96f, RECORDS_OFFSET);
    AddImm(cpu, 0xc971, (uint16_t)SAVED_RECORD_MEMBER);
    Tax(cpu, 0xc975);
    LdyImm(cpu, 0xc976, RECORD_BUFFER);
    LdaImm(cpu, 0xc979, SAVED_RECORDS_BYTES - 1);
    Mvn(cpu, 0xc97c, 0x70, 0x7e);
    return RecordsSort(cpu);
}

/* $81:C97F: Sort the 25 records in RECORD_BUFFER together with the five of the ROM, by total, then
 * times played, then last place. Save the 25 best that belong to files, and the order list
 * of all 30. NEW_RECORD_PLACE is where the last record of the buffer went. Returns carry
 * set. */
static RecompReturn RecordsSort(CpuState *cpu) {
    enum { PLACE = 0x00, OTHER_PLACE = 0x02, SWAPPED = 0xb6, SAVED_PLACE = 0x02 };
    /* Put the five records of the ROM behind the 25. */
    LdxAbs(cpu, 0xc97f, COURSE_WORD);
    LdaLongX(cpu, 0xc982, ROM_RECORDS);
    Tax(cpu, 0xc986);
    LdyImm(cpu, 0xc987, RECORD_BUFFER + SAVED_RECORDS_BYTES);
    LdaImm(cpu, 0xc98a, ROM_RECORDS_BYTES - 1);
    Mvn(cpu, 0xc98d, 0x81, 0x7e);
    /* Offsets of the records, and their numbers 0-29. */
    LdxImm(cpu, 0xc990, 0);
    Txy(cpu, 0xc993);
    do {
        LdaLongX(cpu, 0xc994, RECORD_OFFSETS);
        StaAbsX(cpu, 0xc998, SORT_OFFSETS);
        Tya(cpu, 0xc99b);
        StaAbsX(cpu, 0xc99c, SORT_ORDER);
        Inx(cpu, 0xc99f);
        Inx(cpu, 0xc9a0);
        Iny(cpu, 0xc9a1);
        CpyImm(cpu, 0xc9a2, COURSE_RECORDS);
    } while (Bcc(cpu, 0xc9a5));
    StzDp(cpu, 0xc9a7, PLACE);
    do {
        /* Exchange sort: each place against all behind it. */
        LdyDp(cpu, 0xc9a9, PLACE);
        LdaAbsY(cpu, 0xc9ab, SORT_OFFSETS);
        Tay(cpu, 0xc9ae);
        LdaDp(cpu, 0xc9af, PLACE);
        IncA(cpu, 0xc9b1);
        IncA(cpu, 0xc9b2);
        StaDp(cpu, 0xc9b3, OTHER_PLACE);
        Tax(cpu, 0xc9b5);
        do {
            LdaAbsX(cpu, 0xc9b6, SORT_OFFSETS);
            Tax(cpu, 0xc9b9);
            LdaAbsX(cpu, 0xc9ba, RECORD_BUFFER_TOTAL);
            CmpAbsY(cpu, 0xc9bd, RECORD_BUFFER_TOTAL);
            if (!Bcc(cpu, 0xc9c0)) {
                if (!Bne(cpu, 0xc9c2)) {
                    /* Equal totals: fewer plays first, then the better last place. */
                    LdaAbsX(cpu, 0xc9c4, RECORD_BUFFER_PLAYS);
                    CmpAbsY(cpu, 0xc9c7, RECORD_BUFFER_PLAYS);
                    if (Bcc(cpu, 0xc9ca)) goto exchange;
                    if (!Bne(cpu, 0xc9cc)) {
                        Sep(cpu, 0xc9ce, 0x20);
                        LdaAbsX(cpu, 0xc9d0, RECORD_BUFFER_PLACE);
                        CmpAbsY(cpu, 0xc9d3, RECORD_BUFFER_PLACE);
                        if (Bcc(cpu, 0xc9d6)) goto exchange;
                        Bra(cpu, 0xc9d8);
                    }
                }
            } else {
            exchange:
                /* Exchange the offsets and the numbers. */
                Rep(cpu, 0xc9da, 0x20);
                LdxDp(cpu, 0xc9dc, OTHER_PLACE);
                LdaAbsX(cpu, 0xc9de, SORT_OFFSETS);
                StaDp(cpu, 0xc9e1, SWAPPED);
                LdyDp(cpu, 0xc9e3, PLACE);
                LdaAbsY(cpu, 0xc9e5, SORT_OFFSETS);
                StaAbsX(cpu, 0xc9e8, SORT_OFFSETS);
                LdaDp(cpu, 0xc9eb, SWAPPED);
                StaAbsY(cpu, 0xc9ed, SORT_OFFSETS);
                Pha(cpu, 0xc9f0);
                LdaAbsX(cpu, 0xc9f1, SORT_ORDER);
                StaDp(cpu, 0xc9f4, SWAPPED);
                LdaAbsY(cpu, 0xc9f6, SORT_ORDER);
                StaAbsX(cpu, 0xc9f9, SORT_ORDER);
                LdaDp(cpu, 0xc9fc, SWAPPED);
                StaAbsY(cpu, 0xc9fe, SORT_ORDER);
                Ply(cpu, 0xca01);
            }
            Rep(cpu, 0xca02, 0x20);
            LdaDp(cpu, 0xca04, OTHER_PLACE);
            IncA(cpu, 0xca06);
            IncA(cpu, 0xca07);
            StaDp(cpu, 0xca08, OTHER_PLACE);
            Tax(cpu, 0xca0a);
            CmpImm(cpu, 0xca0b, 0x3c);
        } while (Bcc(cpu, 0xca0e));
        LdaDp(cpu, 0xca10, PLACE);
        IncA(cpu, 0xca12);
        IncA(cpu, 0xca13);
        StaDp(cpu, 0xca14, PLACE);
        CmpImm(cpu, 0xca16, 0x3a);
    } while (Bcc(cpu, 0xca19));
    /* PLACE counts all places, SAVED_PLACE the saved ones. */
    StzDp(cpu, 0xca1b, PLACE);
    StzDp(cpu, 0xca1d, SAVED_PLACE);
    do {
        LdaDp(cpu, 0xca1f, PLACE);
        AslA(cpu, 0xca21);
        Tax(cpu, 0xca22);
        LdaAbsX(cpu, 0xca23, SORT_OFFSETS);
        CmpImm(cpu, 0xca26, LAST_RECORD);
        if (!Bne(cpu, 0xca29)) {
            /* This is the new record, if there is one. */
            LdyDp(cpu, 0xca2b, PLACE);
            StyAbs(cpu, 0xca2d, NEW_RECORD_PLACE);
        }
        /* Records of the ROM keep their own number and are not saved. */
        Tay(cpu, 0xca30);
        LdaAbsY(cpu, 0xca31, RECORD_BUFFER);
        CmpImm(cpu, 0xca34, NO_RECORD);
        if (!Beq(cpu, 0xca37)) {
            AndImm(cpu, 0xca39, 0xff);
            CmpImm(cpu, 0xca3c, FILES);
            if (Bcs(cpu, 0xca3f)) goto next_place;
            /* Remember its place for the next sort. */
            LdaAbsY(cpu, 0xca41, RECORD_BUFFER_PLACE);
            AndImm(cpu, 0xca44, 0xff00);
            OraDp(cpu, 0xca47, SAVED_PLACE);
            StaAbsY(cpu, 0xca49, RECORD_BUFFER_PLACE);
        }
        /* Save it as the next of the 25; the order list gets that number. */
        LdaDp(cpu, 0xca4c, SAVED_PLACE);
        StaAbsX(cpu, 0xca4e, SORT_ORDER);
        LdaWordTable(cpu, 0xca51, RECORD_OFFSETS);
        AddDp(cpu, 0xca57, RECORDS_OFFSET);
        Tax(cpu, 0xca5a);
        for (unsigned i = 0; i < 7; ++i) {
            LdaAbsY(cpu, (uint16_t)(0xca5b + 7 * i), (uint16_t)(RECORD_BUFFER + 2 * i));
            StaLongX(cpu, (uint16_t)(0xca5e + 7 * i), (uint32_t)(SAVED_RECORD_MEMBER + 2 * i));
        }
        IncDp(cpu, 0xca8c, SAVED_PLACE);
    next_place:
        IncDp(cpu, 0xca8e, PLACE);
        LdaDp(cpu, 0xca90, PLACE);
        CmpImm(cpu, 0xca92, COURSE_RECORDS);
    } while (Bcc(cpu, 0xca95));
    /* Save the order list. */
    LdxAbs(cpu, 0xca97, COURSE_WORD);
    LdaLongX(cpu, 0xca9a, COURSE_ORDER_OFFSETS);
    Tax(cpu, 0xca9e);
    LdyImm(cpu, 0xca9f, 0);
    Sep(cpu, 0xcaa2, 0x20);
    do {
        LdaAbsY(cpu, 0xcaa4, SORT_ORDER);
        StaLongX(cpu, 0xcaa7, SAVED_RECORD_ORDER);
        Inx(cpu, 0xcaab);
        Iny(cpu, 0xcaac);
        Iny(cpu, 0xcaad);
        CpyImm(cpu, 0xcaae, 0x3c);
    } while (Bcc(cpu, 0xcab1));
    Rep(cpu, 0xcab3, 0x20);
    Sec(cpu, 0xcab5);
    return Rtl(cpu, 0xcab6);
}

/* $81:F4DB: After a file was erased: in the order list of each course, move the entries of
 * empty records to the end, so that the others close up. */
RecompReturn RecordOrderCompact(CpuState *cpu) {
    enum { COURSE_RECORDS_OFFSET = 0xb6, LAST_ENTRY = 0xb8, ENTRY = 0xba };
    LdaImm(cpu, 0xf4db, 0);
    do {
        /* From the first to the last entry of the course's list. */
        Pha(cpu, 0xf4de);
        LdaWordTable(cpu, 0xf4df, COURSE_ORDER_OFFSETS);
        StaDp(cpu, 0xf4e5, ENTRY);
        LdaLongX(cpu, 0xf4e7, NEXT_COURSE_ORDER_OFFSETS);
        DecA(cpu, 0xf4eb);
        StaDp(cpu, 0xf4ec, LAST_ENTRY);
        LdaLongX(cpu, 0xf4ee, COURSE_RECORD_OFFSETS);
        StaDp(cpu, 0xf4f2, COURSE_RECORDS_OFFSET);
        LdyImm(cpu, 0xf4f4, 0);
        do {
            /* An entry of a saved record that is empty now goes to the end; the others move
             * up. */
            LdxDp(cpu, 0xf4f7, ENTRY);
            LdaLongX(cpu, 0xf4f9, SAVED_RECORD_ORDER);
            AndImm(cpu, 0xf4fd, 0xff);
            CmpImm(cpu, 0xf500, SAVED_RECORDS);
            if (!Bcs(cpu, 0xf503)) {
                Phx(cpu, 0xf505);
                LdaWordTable(cpu, 0xf506, RECORD_OFFSETS);
                AddDp(cpu, 0xf50c, COURSE_RECORDS_OFFSET);
                Tax(cpu, 0xf50f);
                LdaLongX(cpu, 0xf510, SAVED_RECORD_MEMBER);
                Plx(cpu, 0xf514);
                CmpImm(cpu, 0xf515, NO_RECORD);
                if (Bne(cpu, 0xf518)) goto next_entry;
                Sep(cpu, 0xf51a, 0x20);
                LdaLongX(cpu, 0xf51c, SAVED_RECORD_ORDER);
                /* Look at the same place again, for all 30 entries. */
                Pha(cpu, 0xf520);
                do {
                    LdaLongX(cpu, 0xf521, SAVED_RECORD_ORDER_NEXT);
                    StaLongX(cpu, 0xf525, SAVED_RECORD_ORDER);
                    Inx(cpu, 0xf529);
                    CpxDp(cpu, 0xf52a, LAST_ENTRY);
                } while (Bcc(cpu, 0xf52c));
                Pla(cpu, 0xf52e);
                StaLongX(cpu, 0xf52f, SAVED_RECORD_ORDER);
                Rep(cpu, 0xf533, 0x20);
                Bra(cpu, 0xf535);
            } else {
            next_entry:
                IncDp(cpu, 0xf537, ENTRY);
            }
            Iny(cpu, 0xf539);
            CpyImm(cpu, 0xf53a, COURSE_RECORDS);
        } while (Bcc(cpu, 0xf53d));
        Pla(cpu, 0xf53f);
        IncA(cpu, 0xf540);
        CmpImm(cpu, 0xf541, COURSES);
    } while (Bcc(cpu, 0xf544));
    return Rts(cpu, 0xf546);
}

/* $81:FB84: Take COURSE from the file in use, and set how far the player may go on the
 * course map: 0-7, or 8 when the set is finished. */
RecompReturn SaveCourseLoad(CpuState *cpu) {
    /* The course that the file has reached. */
    LdaAbs(cpu, 0xfb84, SAVE_MEMBER);
    LdaWordTable(cpu, 0xfb87, SAVED_COURSE);
    StaAbs(cpu, 0xfb8d, COURSE);
    AslA(cpu, 0xfb90);
    StaAbs(cpu, 0xfb91, COURSE_WORD);
    LdaAbs(cpu, 0xfb94, EXTRA_COURSES);
    if (!Bne(cpu, 0xfb97)) {
        /* First set: 8 when it is finished, otherwise the course, but no more than 7. */
        LdyImm(cpu, 0xfb99, 8);
        LdaLongX(cpu, 0xfb9c, SAVED_FLAGS);
        AndImm(cpu, 0xfba0, FLAG_SET_FINISHED);
        if (!Bne(cpu, 0xfba3)) {
            LdaLongX(cpu, 0xfba5, SAVED_COURSE);
            Tay(cpu, 0xfba9);
            CmpImm(cpu, 0xfbaa, EXTRA_FIRST_COURSE);
            if (!Bcc(cpu, 0xfbad)) {
                LdyImm(cpu, 0xfbaf, 7);
                Bra(cpu, 0xfbb2);
            }
        }
    } else {
        /* Extra set: the same, counted from course 8. */
        LdyImm(cpu, 0xfbb4, 8);
        LdaLongX(cpu, 0xfbb7, SAVED_FLAGS);
        AndImm(cpu, 0xfbbb, FLAG_EXTRA_FINISHED);
        if (!Bne(cpu, 0xfbbe)) {
            LdaLongX(cpu, 0xfbc0, SAVED_COURSE);
            SubImm(cpu, 0xfbc4, EXTRA_FIRST_COURSE);
            Tay(cpu, 0xfbc8);
        }
    }
    /* The cursor of the map starts at the farthest place. */
    Tya(cpu, 0xfbc9);
    StaAbs(cpu, 0xfbca, COURSE_MAP_FURTHEST);
    StaAbs(cpu, 0xfbcd, COURSE_MAP_COURSE);
    AslA(cpu, 0xfbd0);
    StaAbs(cpu, 0xfbd1, COURSE_MAP_COURSE_WORD);
    return Rtl(cpu, 0xfbd4);
}

/* $81:FBD5: Copy the medals of the file in use for all 16 courses to a table for the course
 * map. */
RecompReturn SavedMedalsLoad(CpuState *cpu) {
    LdaAbs(cpu, 0xfbd5, SAVE_MEMBER);
    Xba(cpu, 0xfbd8);
    LsrA(cpu, 0xfbd9);
    LsrA(cpu, 0xfbda);
    Tax(cpu, 0xfbdb);
    LdyImm(cpu, 0xfbdc, 0);
    do {
        LdaLongX(cpu, 0xfbdf, SAVED_MEDAL);
        AndImm(cpu, 0xfbe3, 3);
        StaAbsY(cpu, 0xfbe6, COURSE_MEDALS);
        for (unsigned i = 0; i < 4; ++i)
            Inx(cpu, (uint16_t)(0xfbe9 + i));
        Iny(cpu, 0xfbed);
        Iny(cpu, 0xfbee);
        CpyImm(cpu, 0xfbef, 0x20);
    } while (Bcc(cpu, 0xfbf2));
    return Rtl(cpu, 0xfbf4);
}

const KdcRoutine kdc_save_files_routines[] = {
    { 0x81c310, 3, 0, SaveFilesCheck, NULL },
    { 0x81c369, 3, 0, SaveFilesCount, NULL },
    { 0x81c436, 2, 0, SaveSharedReset, NULL },
    { 0x81c47b, 3, 0, SaveChecksumsWrite, NULL },
    { 0x81c494, 3, 0, SaveChecksumsTest, NULL },
    { 0x81c4b7, 3, 0, SaveChecksum, NULL },
    { 0x81c52d, 3, 0, SaveCountPlay, NULL },
    { 0x81c562, 3, 0, SaveFileErase, NULL },
    { 0x81c5da, 2, 0, SaveFilesRenumber, NULL },
    { 0x81c65b, 3, 0, SaveCourseFinished, NULL },
    { 0x81c775, 3, 0, MedalForTotal, NULL },
    { 0x81c793, 3, 0, SavedMedalLoad, NULL },
    { 0x81c7af, 3, 0, RebuildUnlocks, NULL },
    { 0x81c7e5, 3, 0, UnlocksOfFileInUse, NULL },
    { 0x81c7e8, 3, 0, UnlocksOfFile, NULL },
    { 0x81c8a8, 3, 0, RecordsSortSet, NULL },
    { 0x81c8c6, 3, 0, RecordEnter, NULL },
    { 0x81c961, 3, 0, RecordsSortCourse, NULL },
    { 0x81c97f, 3, 0, RecordsSort, NULL },
    { 0x81f4db, 2, 0, RecordOrderCompact, NULL },
    { 0x81fb84, 3, 0, SaveCourseLoad, NULL },
    { 0x81fbd5, 3, 0, SavedMedalsLoad, NULL },
};
const unsigned kdc_save_files_routine_count =
    sizeof(kdc_save_files_routines) / sizeof(kdc_save_files_routines[0]);
