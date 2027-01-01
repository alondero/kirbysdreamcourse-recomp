#ifndef KDC_NETPLAY_COURSES_H
#define KDC_NETPLAY_COURSES_H

#include "netplay_setup.h"

/* The courses a host can choose for a network match: the game's own two-player menus, the
 * sixteen solo courses, those of loaded packs and the player's saved ones. A choice is kept
 * in the settings as text:
 *     (empty)              the game's own menus
 *     solo:3  extra:3      a solo or extra solo course, from 1
 *     pack:<sha256>:3      a course of the pack with this hash, from 1
 *     file:3               course-03.kdccourse */
enum { KDC_NETPLAY_COURSE_TEXT = 96 };

/* Looks at the files again. */
void KdcNetplayCoursesRefresh(void);
/* Choices other than the first kind, in menu order. */
int KdcNetplayCourseCount(void);
bool KdcNetplayCourseGet(int index, char value[KDC_NETPLAY_COURSE_TEXT], char *label, size_t label_size);
/* What a choice offers to the other player. `file` gets the bytes of a saved course, for the
 * caller to free, or NULL. When the choice cannot be played, `message` says why. */
bool KdcNetplayCourseOffer(const char *value, KdcCourseOffer *offer, uint8_t **file,
                           char *message, size_t message_size);

#endif
