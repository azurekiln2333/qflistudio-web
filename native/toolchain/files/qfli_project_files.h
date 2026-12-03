#ifndef QFLI_PROJECT_FILES_H
#define QFLI_PROJECT_FILES_H

#include <stddef.h>

typedef enum {
    QFLI_PROJECT_FILES_OK = 0,
    QFLI_PROJECT_FILES_INVALID,
    QFLI_PROJECT_FILES_TOO_LARGE,
    QFLI_PROJECT_FILES_IO
} qfli_project_files_result;

#ifdef __cplusplus
extern "C" {
#endif

/* Opens a caller-owned project root. The input must already be valid UTF-8,
 * supplied as an explicit-length byte slice. No Unicode decoder runs here.
 * It accepts the canonical absolute root spelling, including
 * "/", with a maximum length of 4096 bytes. A successful descriptor is an
 * owned, readable directory descriptor and must be closed by the caller.
 * Every failure leaves out_root_fd at -1. */
qfli_project_files_result qfli_project_root_open(
    const unsigned char *path, size_t length, int *out_root_fd);

/* Opens a caller-owned regular file below borrowed_root_fd. The entry must
 * already be valid UTF-8. It is a relative byte slice of at most 240 bytes and at most
 * 64 components. The borrowed root descriptor remains open and unchanged on
 * every path. A successful file descriptor must be closed by the caller.
 * Every failure leaves out_file_fd at -1. */
qfli_project_files_result qfli_project_entry_open(
    int borrowed_root_fd, const unsigned char *entry, size_t length,
    int *out_file_fd);

#ifdef __cplusplus
}
#endif

#endif
