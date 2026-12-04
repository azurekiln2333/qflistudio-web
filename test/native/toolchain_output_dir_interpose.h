/* Test-library-only preinclude. Load libc declarations before remapping.
 * This header applies only to qfli_output_dir.c's hosted test object. */
#ifndef _GNU_SOURCE
#define _GNU_SOURCE 1
#endif
#ifndef QFLI_TOOLCHAIN_OUTPUT_DIR_INTERPOSE_H
#define QFLI_TOOLCHAIN_OUTPUT_DIR_INTERPOSE_H

#include <errno.h>
#include <fcntl.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>

#include "qfli_output_dir.h"

int qfli_output_dir_test_open(const char *path, int flags, ...);
int qfli_output_dir_test_openat(int parent, const char *path, int flags, ...);
int qfli_output_dir_test_fstat(int descriptor, struct stat *metadata);
int qfli_output_dir_test_close(int descriptor);
uid_t qfli_output_dir_test_geteuid(void);
void *qfli_output_dir_test_malloc(size_t size);
void qfli_output_dir_test_free(void *pointer);

#undef open
#define open qfli_output_dir_test_open
#undef openat
#define openat qfli_output_dir_test_openat
#undef fstat
#define fstat qfli_output_dir_test_fstat
#undef close
#define close qfli_output_dir_test_close
#undef geteuid
#define geteuid qfli_output_dir_test_geteuid
#undef malloc
#define malloc qfli_output_dir_test_malloc
#undef free
#define free qfli_output_dir_test_free

#endif
