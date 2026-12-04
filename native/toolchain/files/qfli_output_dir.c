#ifndef _GNU_SOURCE
#define _GNU_SOURCE 1
#endif

#include "qfli_output_dir.h"

#include <errno.h>
#include <fcntl.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>

#define QFLI_OUTPUT_DIR_WALK_FLAGS \
    (O_PATH | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC)
#define QFLI_OUTPUT_DIR_FINAL_FLAGS \
    (O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC)

static int canonical_path(const unsigned char *path, size_t length) {
    if (path == NULL || length == 0 || length == SIZE_MAX || path[0] != '/') {
        return 0;
    }
    if (length == 1U) {
        return 1;
    }

    size_t component_start = 1U;
    for (size_t index = 1U; index < length; ++index) {
        unsigned char byte = path[index];
        if (byte == 0U) {
            return 0;
        }
        if (byte != '/') {
            continue;
        }
        size_t component_length = index - component_start;
        if (component_length == 0U ||
            (component_length == 1U && path[component_start] == '.') ||
            (component_length == 2U && path[component_start] == '.' &&
             path[component_start + 1U] == '.')) {
            return 0;
        }
        component_start = index + 1U;
    }

    size_t component_length = length - component_start;
    return component_length != 0U &&
           !(component_length == 1U && path[component_start] == '.') &&
           !(component_length == 2U && path[component_start] == '.' &&
             path[component_start + 1U] == '.');
}

/* Linux retires a descriptor even when close reports EINTR. Clear ownership
 * before the single close call; never retry a descriptor number. */
static int close_owned(int *descriptor) {
    int owned = *descriptor;
    *descriptor = -1;
    return owned < 0 ? 0 : close(owned);
}

static int open_root(int flags) {
    int descriptor;
    do {
        descriptor = open("/", flags);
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

static int valid_final_directory(const struct stat *metadata, uid_t owner) {
    return S_ISDIR(metadata->st_mode) && metadata->st_uid == owner &&
           (metadata->st_mode & 07777U) == 0700U;
}

qfli_output_dir_result qfli_output_dir_open(
    const unsigned char *path, size_t length, int *out_fd) {
    if (out_fd == NULL) {
        return QFLI_OUTPUT_DIR_INVALID;
    }
    *out_fd = -1;
    if (!canonical_path(path, length)) {
        return QFLI_OUTPUT_DIR_INVALID;
    }

    /* Grammar validation precedes this sole path allocation. Rejecting
     * SIZE_MAX above makes the terminator addition representable. */
    char *storage = malloc(length + 1U);
    if (storage == NULL) {
        return QFLI_OUTPUT_DIR_NO_MEMORY;
    }
    memcpy(storage, path, length);
    storage[length] = '\0';

    uid_t owner = geteuid();
    int current = -1;
    int next = -1;
    int final_fd = -1;
    struct stat metadata;
    qfli_output_dir_result result = QFLI_OUTPUT_DIR_IO;

    if (length == 1U) {
        current = open_root(QFLI_OUTPUT_DIR_FINAL_FLAGS);
        if (current < 0 || stat_descriptor(current, &metadata) < 0) {
            goto cleanup;
        }
        if (!valid_final_directory(&metadata, owner)) {
            result = QFLI_OUTPUT_DIR_INVALID;
            goto cleanup;
        }
        if (geteuid() != owner) {
            result = QFLI_OUTPUT_DIR_INVALID;
            goto cleanup;
        }
        final_fd = current;
        current = -1;
        result = QFLI_OUTPUT_DIR_OK;
        goto cleanup;
    }

    current = open_root(QFLI_OUTPUT_DIR_WALK_FLAGS);
    if (current < 0 || stat_descriptor(current, &metadata) < 0) {
        goto cleanup;
    }
    if (!S_ISDIR(metadata.st_mode)) {
        result = QFLI_OUTPUT_DIR_INVALID;
        goto cleanup;
    }

    char *component = storage + 1U;
    for (;;) {
        char *separator = strchr(component, '/');
        int final = separator == NULL;
        if (separator != NULL) {
            *separator = '\0';
        }

        next = open_component(current, component,
                              final ? QFLI_OUTPUT_DIR_FINAL_FLAGS
                                    : QFLI_OUTPUT_DIR_WALK_FLAGS);
        if (next < 0 || stat_descriptor(next, &metadata) < 0) {
            goto cleanup;
        }
        if (final) {
            if (!valid_final_directory(&metadata, owner)) {
                result = QFLI_OUTPUT_DIR_INVALID;
                goto cleanup;
            }
            if (close_owned(&current) < 0) {
                goto cleanup;
            }
            if (geteuid() != owner) {
                result = QFLI_OUTPUT_DIR_INVALID;
                goto cleanup;
            }
            final_fd = next;
            next = -1;
            result = QFLI_OUTPUT_DIR_OK;
            break;
        }
        if (!S_ISDIR(metadata.st_mode)) {
            result = QFLI_OUTPUT_DIR_INVALID;
            goto cleanup;
        }
        if (close_owned(&current) < 0) {
            goto cleanup;
        }
        current = next;
        next = -1;
        component = separator + 1U;
    }

cleanup:
    if (close_owned(&next) < 0) {
        result = QFLI_OUTPUT_DIR_IO;
    }
    if (close_owned(&current) < 0) {
        result = QFLI_OUTPUT_DIR_IO;
    }
    free(storage);
    if (result == QFLI_OUTPUT_DIR_OK) {
        *out_fd = final_fd;
    } else if (close_owned(&final_fd) < 0) {
        result = QFLI_OUTPUT_DIR_IO;
    }
    return result;
}
