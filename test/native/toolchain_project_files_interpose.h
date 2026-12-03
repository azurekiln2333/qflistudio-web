/* Test-library-only preinclude. Never apply this header to the harness or a
 * production build: libc declarations must exist before call-name remapping. */
#ifndef _GNU_SOURCE
#define _GNU_SOURCE 1
#endif
#ifndef QFLI_TOOLCHAIN_PROJECT_FILES_INTERPOSE_H
#define QFLI_TOOLCHAIN_PROJECT_FILES_INTERPOSE_H

#include <errno.h>
#include <fcntl.h>
#include <stddef.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>

#include "qfli_project_files.h"

int qfli_project_test_open(const char *path, int flags, ...);
int qfli_project_test_openat(int parent, const char *path, int flags, ...);
int qfli_project_test_fstat(int descriptor, struct stat *metadata);
int qfli_project_test_fcntl(int descriptor, int command, ...);
int qfli_project_test_close(int descriptor);
uid_t qfli_project_test_geteuid(void);

#undef open
#define open qfli_project_test_open
#undef openat
#define openat qfli_project_test_openat
#undef fstat
#define fstat qfli_project_test_fstat
#undef fcntl
#define fcntl qfli_project_test_fcntl
#undef close
#define close qfli_project_test_close
#undef geteuid
#define geteuid qfli_project_test_geteuid

#endif
