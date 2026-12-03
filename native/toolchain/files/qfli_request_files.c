#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif

#include "qfli_request_files.h"

#include <errno.h>
#include <fcntl.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>

#define QFLI_REQUEST_MAX_BYTES 65536u
#define QFLI_DIRECTORY_FLAGS (O_PATH | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC)
#define QFLI_REQUEST_FLAGS (O_RDONLY | O_NOFOLLOW | O_CLOEXEC | O_NONBLOCK)

static int path_is_canonical(const unsigned char *path, size_t length) {
    if (path == NULL || length < 2 || length == SIZE_MAX || path[0] != '/' ||
        memchr(path, 0, length) != NULL) {
        return 0;
    }
    size_t start = 1;
    for (size_t index = 1; index <= length; ++index) {
        if (index != length && path[index] != '/') {
            continue;
        }
        size_t component_length = index - start;
        if (component_length == 0 ||
            (component_length == 1 && path[start] == '.') ||
            (component_length == 2 && path[start] == '.' && path[start + 1] == '.')) {
            return 0;
        }
        start = index + 1;
    }
    return 1;
}

static int open_root(void) {
    int descriptor;
    do {
        descriptor = open("/", QFLI_DIRECTORY_FLAGS);
    } while (descriptor < 0 && errno == EINTR);
    return descriptor;
}

static int open_component(int parent, const char *component, int flags) {
    int descriptor;
    do {
        descriptor = openat(parent, component, flags);
    } while (descriptor < 0 && errno == EINTR);
    return descriptor;
}

static int stat_descriptor(int descriptor, struct stat *metadata) {
    int status;
    do {
        status = fstat(descriptor, metadata);
    } while (status < 0 && errno == EINTR);
    return status;
}

/* Linux retires the descriptor even when close reports EINTR. Clear ownership
 * before the call and never retry: its number may already have been reused. */
static int close_descriptor(int *descriptor) {
    int owned = *descriptor;
    *descriptor = -1;
    return owned < 0 ? 0 : close(owned);
}

static int same_identity_and_access(const struct stat *first,
                                    const struct stat *second) {
    return first->st_dev == second->st_dev && first->st_ino == second->st_ino &&
           first->st_mode == second->st_mode && first->st_uid == second->st_uid &&
           first->st_gid == second->st_gid;
}

static int same_file_metadata(const struct stat *first, const struct stat *second) {
    /* Reading can update atime. Do not treat that expected change as mutation. */
    return same_identity_and_access(first, second) &&
           first->st_size == second->st_size && first->st_nlink == second->st_nlink &&
           first->st_mtim.tv_sec == second->st_mtim.tv_sec &&
           first->st_mtim.tv_nsec == second->st_mtim.tv_nsec &&
           first->st_ctim.tv_sec == second->st_ctim.tv_sec &&
           first->st_ctim.tv_nsec == second->st_ctim.tv_nsec;
}

qfli_files_result qfli_request_read_owned(const unsigned char *path,
                                        size_t length,
                                        qfli_request_bytes *out) {
    if (out == NULL) {
        return QFLI_FILES_INVALID;
    }
    out->data = NULL;
    out->length = 0;
    if (!path_is_canonical(path, length)) {
        return QFLI_FILES_INVALID;
    }

    /* Split only an owned copy. The caller need not provide a terminator, and
     * no later pathname lookup can use a changed caller-owned path string. */
    char *components = malloc(length + 1);
    if (components == NULL) {
        return QFLI_FILES_NO_MEMORY;
    }
    memcpy(components, path, length);
    components[length] = '\0';

    uid_t owner = geteuid();
    int parent = -1;
    int file = -1;
    unsigned char *data = NULL;
    size_t received = 0;
    qfli_files_result result = QFLI_FILES_IO;
    struct stat parent_before;
    struct stat file_before;
    struct stat parent_after;
    struct stat file_after;

    parent = open_root();
    if (parent < 0) {
        goto cleanup;
    }
    char *component = components + 1;
    char *separator;
    while ((separator = strchr(component, '/')) != NULL) {
        *separator = '\0';
        int next = open_component(parent, component, QFLI_DIRECTORY_FLAGS);
        if (next < 0) {
            goto cleanup;
        }
        int previous = parent;
        parent = next;
        if (close_descriptor(&previous) < 0) {
            goto cleanup;
        }
        component = separator + 1;
    }

    if (stat_descriptor(parent, &parent_before) < 0) {
        goto cleanup;
    }
    if (!S_ISDIR(parent_before.st_mode) || parent_before.st_uid != owner) {
        result = QFLI_FILES_INVALID;
        goto cleanup;
    }

    /* Exactly one successful leaf open. O_NONBLOCK avoids waiting on a FIFO
     * before fstat can reject it. Only this fd supplies metadata and bytes. */
    file = open_component(parent, component, QFLI_REQUEST_FLAGS);
    if (file < 0 || stat_descriptor(file, &file_before) < 0) {
        goto cleanup;
    }
    if (!S_ISREG(file_before.st_mode) || file_before.st_uid != owner ||
        (file_before.st_mode & 07777u) != 0600u || file_before.st_size < 0) {
        result = QFLI_FILES_INVALID;
        goto cleanup;
    }
    if (file_before.st_size > (off_t)QFLI_REQUEST_MAX_BYTES) {
        result = QFLI_FILES_TOO_LARGE;
        goto cleanup;
    }

    /* The extra byte detects growth beyond the cap and probes EOF for a
     * 65536-byte request. Never allocate from an unchecked stat size. */
    const size_t capacity = (size_t)QFLI_REQUEST_MAX_BYTES + 1;
    data = malloc(capacity);
    if (data == NULL) {
        result = QFLI_FILES_NO_MEMORY;
        goto cleanup;
    }
    while (received < capacity) {
        ssize_t count = read(file, data + received, capacity - received);
        if (count < 0) {
            if (errno == EINTR) {
                continue;
            }
            goto cleanup;
        }
        if (count == 0) {
            break;
        }
        received += (size_t)count;
        if (received > QFLI_REQUEST_MAX_BYTES) {
            result = QFLI_FILES_TOO_LARGE;
            goto cleanup;
        }
    }
    if (stat_descriptor(file, &file_after) < 0 ||
        stat_descriptor(parent, &parent_after) < 0) {
        goto cleanup;
    }
    if (!same_file_metadata(&file_before, &file_after) ||
        received != (size_t)file_before.st_size ||
        !same_identity_and_access(&parent_before, &parent_after) ||
        geteuid() != owner) {
        result = QFLI_FILES_INVALID;
        goto cleanup;
    }
    result = QFLI_FILES_OK;

cleanup:
    if (close_descriptor(&file) < 0 && result == QFLI_FILES_OK) {
        result = QFLI_FILES_IO;
    }
    if (close_descriptor(&parent) < 0 && result == QFLI_FILES_OK) {
        result = QFLI_FILES_IO;
    }
    free(components);
    if (result == QFLI_FILES_OK) {
        out->data = data;
        out->length = received;
    } else {
        free(data);
    }
    return result;
}

void qfli_request_bytes_release(qfli_request_bytes *bytes) {
    if (bytes == NULL) {
        return;
    }
    free(bytes->data);
    bytes->data = NULL;
    bytes->length = 0;
}
