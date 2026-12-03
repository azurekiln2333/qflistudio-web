#ifndef _GNU_SOURCE
#define _GNU_SOURCE 1
#endif

#ifndef QFLI_TOOLCHAIN_REQUEST_FILES_INTERPOSE_H
#define QFLI_TOOLCHAIN_REQUEST_FILES_INTERPOSE_H

#include <errno.h>
#include <fcntl.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>

#include "qfli_request_files.h"

int qfli_test_open(const char *path, int flags, ...);
int qfli_test_openat(int parent, const char *path, int flags, ...);
int qfli_test_fstat(int descriptor, struct stat *metadata);
ssize_t qfli_test_read(int descriptor, void *buffer, size_t count);
int qfli_test_close(int descriptor);
uid_t qfli_test_geteuid(void);
void *qfli_test_malloc(size_t size);
void qfli_test_free(void *pointer);

#undef open
#define open qfli_test_open
#undef openat
#define openat qfli_test_openat
#undef fstat
#define fstat qfli_test_fstat
#undef read
#define read qfli_test_read
#undef close
#define close qfli_test_close
#undef geteuid
#define geteuid qfli_test_geteuid
#undef malloc
#define malloc qfli_test_malloc
#undef free
#define free qfli_test_free

#endif
