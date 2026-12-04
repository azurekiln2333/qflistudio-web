#ifndef _GNU_SOURCE
#define _GNU_SOURCE 1
#endif

#include "qfli_project_files.h"

#include <errno.h>
#include <fcntl.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>

#define QFLI_PROJECT_ROOT_LIMIT 4096U
#define QFLI_PROJECT_ENTRY_LIMIT 240U
#define QFLI_PROJECT_COMPONENT_LIMIT 64U
#define QFLI_PROJECT_WALK_FLAGS \
    (O_PATH | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC)
#define QFLI_PROJECT_ROOT_FLAGS \
    (O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC)
#define QFLI_PROJECT_FILE_FLAGS \
    (O_RDONLY | O_NOFOLLOW | O_CLOEXEC | O_NONBLOCK)

static int close_owned(int *descriptor) {
    int owned = *descriptor;
    *descriptor = -1;
    return owned < 0 ? 0 : close(owned);
}

static int open_root_anchor(int flags) {
    int descriptor;
    do {
        descriptor = open("/", flags);
    } while (descriptor < 0 && errno == EINTR);
    return descriptor;
}

static int open_component(int parent, const char *name, int flags) {
    int descriptor;
    do {
        descriptor = openat(parent, name, flags);
    } while (descriptor < 0 && errno == EINTR);
    return descriptor;
}

static int stat_descriptor(int descriptor, struct stat *metadata) {
    int result;
    do {
        result = fstat(descriptor, metadata);
    } while (result < 0 && errno == EINTR);
    return result;
}

static int descriptor_flags(int descriptor) {
    int flags;
    do {
        flags = fcntl(descriptor, F_GETFL);
    } while (flags < 0 && errno == EINTR);
    return flags;
}

static int canonical_components(const unsigned char *path, size_t length,
                                int entry) {
    size_t start = 0;
    size_t components = 0;
    size_t index;
    for (index = 0; index <= length; ++index) {
        if (index < length) {
            unsigned char byte = path[index];
            if (byte == 0 || (entry &&
                (byte < 0x20U || byte == 0x7fU || byte == ':' || byte == '\\'))) {
                return 0;
            }
            if (byte != '/') {
                continue;
            }
        }
        if (index == start ||
            (index - start == 1U && path[start] == '.') ||
            (index - start == 2U && path[start] == '.' && path[start + 1U] == '.')) {
            return 0;
        }
        ++components;
        if (entry && components > QFLI_PROJECT_COMPONENT_LIMIT) {
            return 0;
        }
        start = index + 1U;
    }
    return 1;
}

qfli_project_files_result qfli_project_root_open(
    const unsigned char *path, size_t length, int *out_root_fd) {
    char storage[QFLI_PROJECT_ROOT_LIMIT + 1U];
    char *component;
    int current = -1;
    int next = -1;
    struct stat metadata;
    uid_t owner;
    qfli_project_files_result result = QFLI_PROJECT_FILES_IO;

    if (out_root_fd == NULL) {
        return QFLI_PROJECT_FILES_INVALID;
    }
    *out_root_fd = -1;
    if (path == NULL || length == 0) {
        return QFLI_PROJECT_FILES_INVALID;
    }
    if (length > QFLI_PROJECT_ROOT_LIMIT) {
        return QFLI_PROJECT_FILES_TOO_LARGE;
    }
    if (path[0] != '/' ||
        (length > 1U && !canonical_components(path + 1U, length - 1U, 0))) {
        return QFLI_PROJECT_FILES_INVALID;
    }
    memcpy(storage, path, length);
    storage[length] = '\0';
    owner = geteuid();
    current = open_root_anchor(length == 1U ? QFLI_PROJECT_ROOT_FLAGS
                                          : QFLI_PROJECT_WALK_FLAGS);
    if (current < 0 || stat_descriptor(current, &metadata) < 0) {
        goto cleanup;
    }
    if (!S_ISDIR(metadata.st_mode)) {
        result = QFLI_PROJECT_FILES_INVALID;
        goto cleanup;
    }
    component = storage + 1U;
    while (*component != '\0') {
        char *separator = strchr(component, '/');
        int final = separator == NULL;
        if (separator != NULL) {
            *separator = '\0';
        }
        next = open_component(current, component,
                              final ? QFLI_PROJECT_ROOT_FLAGS : QFLI_PROJECT_WALK_FLAGS);
        if (next < 0 || stat_descriptor(next, &metadata) < 0) {
            goto cleanup;
        }
        if (!S_ISDIR(metadata.st_mode)) {
            result = QFLI_PROJECT_FILES_INVALID;
            goto cleanup;
        }
        if (close_owned(&current) < 0) {
            goto cleanup;
        }
        current = next;
        next = -1;
        if (final) {
            break;
        }
        component = separator + 1U;
    }
    if (metadata.st_uid != owner || geteuid() != owner) {
        result = QFLI_PROJECT_FILES_INVALID;
        goto cleanup;
    }
    *out_root_fd = current;
    current = -1;
    result = QFLI_PROJECT_FILES_OK;

cleanup:
    if (close_owned(&next) < 0) {
        result = QFLI_PROJECT_FILES_IO;
    }
    if (close_owned(&current) < 0) {
        result = QFLI_PROJECT_FILES_IO;
    }
    return result;
}

qfli_project_files_result qfli_project_entry_open(
    int borrowed_root_fd, const unsigned char *entry, size_t length,
    int *out_file_fd) {
    char storage[QFLI_PROJECT_ENTRY_LIMIT + 1U];
    char *component;
    int current = -1;
    int next = -1;
    int parent;
    int flags;
    struct stat metadata;
    uid_t owner;
    qfli_project_files_result result = QFLI_PROJECT_FILES_IO;

    if (out_file_fd == NULL) {
        return QFLI_PROJECT_FILES_INVALID;
    }
    *out_file_fd = -1;
    if (entry == NULL || length == 0 || borrowed_root_fd < 0) {
        return QFLI_PROJECT_FILES_INVALID;
    }
    if (length > QFLI_PROJECT_ENTRY_LIMIT) {
        return QFLI_PROJECT_FILES_TOO_LARGE;
    }
    if (!canonical_components(entry, length, 1)) {
        return QFLI_PROJECT_FILES_INVALID;
    }
    memcpy(storage, entry, length);
    storage[length] = '\0';
    owner = geteuid();
    if (stat_descriptor(borrowed_root_fd, &metadata) < 0) {
        goto cleanup;
    }
    if (!S_ISDIR(metadata.st_mode) || metadata.st_uid != owner) {
        result = QFLI_PROJECT_FILES_INVALID;
        goto cleanup;
    }
    flags = descriptor_flags(borrowed_root_fd);
    if (flags < 0) {
        goto cleanup;
    }
    if ((flags & O_PATH) != 0 || (flags & O_ACCMODE) != O_RDONLY) {
        result = QFLI_PROJECT_FILES_INVALID;
        goto cleanup;
    }
    parent = borrowed_root_fd;
    component = storage;
    for (;;) {
        char *separator = strchr(component, '/');
        int final = separator == NULL;
        if (separator != NULL) {
            *separator = '\0';
        }
        next = open_component(parent, component,
                              final ? QFLI_PROJECT_FILE_FLAGS : QFLI_PROJECT_WALK_FLAGS);
        if (next < 0 || stat_descriptor(next, &metadata) < 0) {
            goto cleanup;
        }
        if (final) {
            if (!S_ISREG(metadata.st_mode) || metadata.st_uid != owner ||
                geteuid() != owner) {
                result = QFLI_PROJECT_FILES_INVALID;
                goto cleanup;
            }
            if (close_owned(&current) < 0) {
                goto cleanup;
            }
            *out_file_fd = next;
            next = -1;
            result = QFLI_PROJECT_FILES_OK;
            break;
        }
        if (!S_ISDIR(metadata.st_mode)) {
            result = QFLI_PROJECT_FILES_INVALID;
            goto cleanup;
        }
        if (close_owned(&current) < 0) {
            goto cleanup;
        }
        current = next;
        next = -1;
        parent = current;
        component = separator + 1U;
    }

cleanup:
    if (close_owned(&next) < 0) {
        result = QFLI_PROJECT_FILES_IO;
    }
    if (close_owned(&current) < 0) {
        result = QFLI_PROJECT_FILES_IO;
    }
    return result;
}
