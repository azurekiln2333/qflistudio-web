#ifndef QFLI_OUTPUT_DIR_H
#define QFLI_OUTPUT_DIR_H

#include <stddef.h>

typedef enum {
    QFLI_OUTPUT_DIR_OK = 0,
    QFLI_OUTPUT_DIR_INVALID,
    QFLI_OUTPUT_DIR_NO_MEMORY,
    QFLI_OUTPUT_DIR_IO
} qfli_output_dir_result;

#ifdef __cplusplus
extern "C" {
#endif

/* Opens an existing output directory from a borrowed, explicit-length,
 * decoded UTF-8 path. The absolute path must use canonical components; "/"
 * is allowed. No total path-byte or component-count limit is imposed.
 *
 * The opened directory must belong to the process effective UID and have
 * permission and special bits exactly 0700. Every failure leaves out_fd at
 * -1. A successful descriptor is owned by the caller and remains open until
 * the caller closes it. This function creates, changes, or writes nothing.
 *
 * INVALID covers null/empty arguments, malformed path spelling, embedded
 * NUL, and unsafe final type, owner, or mode. NO_MEMORY reports allocation
 * failure. IO reports syscall and cleanup failures. The function is silent.
 */
qfli_output_dir_result qfli_output_dir_open(
    const unsigned char *path, size_t length, int *out_fd);

#ifdef __cplusplus
}
#endif

#endif
