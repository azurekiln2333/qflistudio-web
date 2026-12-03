#ifndef QFLI_REQUEST_FILES_H
#define QFLI_REQUEST_FILES_H

#include <stddef.h>

typedef struct {
    unsigned char *data;
    size_t length;
} qfli_request_bytes;

typedef enum {
    QFLI_FILES_OK = 0,
    QFLI_FILES_INVALID,
    QFLI_FILES_TOO_LARGE,
    QFLI_FILES_NO_MEMORY,
    QFLI_FILES_IO
} qfli_files_result;

#ifdef __cplusplus
extern "C" {
#endif

/* Linux/Android only. Path is an absolute, component-canonical byte string of
 * the given length, without embedded NUL; no trailing terminator is required.
 * Every component is opened without following links. Search-only ancestors
 * are allowed. The containing directory and the regular, exactly mode-0600
 * file must belong to the process's actual effective UID.
 *
 * Reads at most 65536 raw bytes, unchanged; this does not validate UTF-8, JSON,
 * an envelope, a session lease or snapshot provenance. It emits no output.
 * A successful buffer is owned by the caller, even for an empty file. Only
 * length bytes are meaningful; no text terminator is promised. Release it
 * before reusing out. This function clears out but does not free a prior value.
 *
 * Every failure leaves out->data NULL and out->length zero (when out is not
 * NULL). INVALID covers argument/path form, unsafe owner/type/mode and detected
 * metadata/content-length changes. TOO_LARGE covers initial or streamed size
 * above 65536. NO_MEMORY covers allocation failure. IO covers failed syscalls,
 * including path resolution/permissions and descriptor closure. No errno value
 * is part of this private API. All acquired resources are retired on failure.
 */
qfli_files_result qfli_request_read_owned(const unsigned char *path,
                                        size_t length,
                                        qfli_request_bytes *out);

/* Accepts NULL or an initialized result; clears data/length. Repeated release
 * is safe. A buffer from a successful read must be released exactly once. */
void qfli_request_bytes_release(qfli_request_bytes *bytes);

#ifdef __cplusplus
}
#endif

#endif
