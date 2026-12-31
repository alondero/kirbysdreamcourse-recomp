/* One saved course of the hole editor, number 7, for tests of what lists them. Reading and
 * checking real ones has its own test: tests/netplay_setup_test.c. */
#include "editor_course.h"

#include <stdio.h>
#include <stdlib.h>

static bool saved_course_broken;

bool KdcEditorCourseReadSaved(int number, uint8_t **bytes, size_t *size, char name[KDC_COURSE_NAME])
{
    if (number != 7) return false;
    *size = 40;
    *bytes = calloc(1, *size);
    snprintf(name, KDC_COURSE_NAME, "Meadow");
    return *bytes != NULL;
}

bool KdcEditorCourseBuild(const uint8_t *bytes, size_t size, const uint8_t *rom, size_t rom_size,
                          uint8_t **ips, size_t *ips_size, char *message, size_t message_size)
{
    (void)bytes; (void)size; (void)rom; (void)rom_size; (void)ips; (void)ips_size;
    if (saved_course_broken) snprintf(message, message_size, "Hole 1 isn't finished: it needs a tee");
    return !saved_course_broken;
}
