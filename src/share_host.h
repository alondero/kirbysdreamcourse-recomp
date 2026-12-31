#ifndef KDC_SHARE_HOST_H
#define KDC_SHARE_HOST_H

#include <stdbool.h>
#include <stddef.h>

/* Sharing with other programs: the clipboard, files dropped on the window, and the command
 * line. docs/sharing.md. */

/* --share-encode FILE and --share-decode CODE FILE. 0 to go on, else 1 for done or -1. */
int KdcShareParseArgs(int *argc, char **argv);
void KdcShareInitialize(void);
bool KdcShareCopyText(const char *text);
size_t KdcSharePasteText(char *text, size_t size);
/* A .kdchole, .kdccourse, .ips or .kdcreplay that landed on any screen but the editor's. */
void KdcShareFile(const char *path);
/* The user's ROM in memory, for building patches. */
const unsigned char *KdcShareRom(size_t *size);

#endif
