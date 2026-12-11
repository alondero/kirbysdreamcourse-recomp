#ifndef HOST_PATHS_H
#define HOST_PATHS_H
#include <stdbool.h>
#include <stddef.h>
bool snesrecomp_exe_dir_path(const char *leaf, char *out, size_t cap);
bool snesrecomp_user_dir_path(const char *leaf, char *out, size_t cap);
#endif
