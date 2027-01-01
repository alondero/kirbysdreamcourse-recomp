#ifndef KDC_EDITOR_COURSE_H
#define KDC_EDITOR_COURSE_H

#include "course_pack.h"
#include "hole_editor.h"
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* The player's own eight-hole courses. One course is open at a time and the
 * hole being edited is kdc_editor; everything is saved without asking. */
enum { KDC_COURSE_HOLES = 8, KDC_COURSE_NAME = 24, KDC_COURSE_LIBRARY = 32 };
typedef enum { KDC_HOLE_EMPTY, KDC_HOLE_UNFINISHED, KDC_HOLE_READY } KdcCourseHoleState;

/* Finds saved courses and opens the last one, or makes the first. Holes
 * saved by earlier versions become a course. */
void KdcEditorCourseStart(void);
/* Forgets everything in memory; for tests. */
void KdcEditorCourseReset(void);

int KdcEditorCourseCount(void);
int KdcEditorCourseCurrent(void);
const char *KdcEditorCourseName(int index);
/* Printable characters only, trimmed to fit. */
void KdcEditorCourseRename(const char *name);
bool KdcEditorCourseNew(void);
bool KdcEditorCourseOpen(int index);
bool KdcEditorCourseDelete(int index);

int KdcEditorCourseHole(void);
void KdcEditorCourseGo(int hole);
KdcCourseHoleState KdcEditorCourseHoleState(int hole);
/* What the hole still needs, or NULL. */
const char *KdcEditorCourseHoleProblem(int hole);
void KdcEditorCourseSwap(int hole);       /* with the open hole */
void KdcEditorCourseDuplicate(int hole);  /* open hole over another */
void KdcEditorCourseClear(void);

/* Writes changes, if any. False when they could not be written. */
bool KdcEditorCourseSave(void);
bool KdcEditorCourseDirty(void);

/* Where the open course is exported to. */
bool KdcEditorCoursePatchPath(char *path, size_t path_size);
/* Results are sentences for the player; false means it did not happen. */
bool KdcEditorCourseExport(const uint8_t *rom, size_t rom_size, char *path, size_t path_size,
                           char *message, size_t message_size);
bool KdcEditorCourseAddToGame(const uint8_t *rom, size_t rom_size,
                              char *message, size_t message_size);
/* Accepts a course patch, a saved course, a single hole or another pack. */
bool KdcEditorCourseImport(const uint8_t *bytes, size_t size, const char *name,
                           char *message, size_t message_size);


/* From outside the editor. A single hole goes to the first empty hole of the open course, or
 * of a new one, and stays open there. */
bool KdcEditorCourseAddHole(const uint8_t *bytes, size_t size, char *message, size_t message_size);
/* A course patch or another pack, to play: a copy goes to the packs. */
bool KdcEditorCourseInstall(const uint8_t *ips, size_t size, const char *name,
                            char *message, size_t message_size);
/* The .kdchole bytes of a pack's hole; 0 for a hole of the game. */
size_t KdcEditorCoursePackHole(const KdcCoursePack *pack, unsigned course, unsigned hole, uint8_t *bytes);

/* Saved courses for a network match, read without opening them in the editor. `number` is that of
 * course-NN.kdccourse. The caller frees the bytes. */
enum { KDC_COURSE_FILE_NUMBERS = 100 };
bool KdcEditorCourseReadSaved(int number, uint8_t **bytes, size_t *size, char name[KDC_COURSE_NAME]);
/* Whether every hole of these bytes that has anything on it can be played, and at least one
 * can. They may come from anyone. With a ROM it also builds the course's patch, which the
 * caller frees. A failure leaves a sentence. */
bool KdcEditorCourseBuild(const uint8_t *bytes, size_t size, const uint8_t *rom, size_t rom_size,
                          uint8_t **ips, size_t *ips_size, char *message, size_t message_size);

#endif
