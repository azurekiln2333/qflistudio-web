/* Hosted test-only API reporter and deterministic syscall interposer.
 * This is not a toolchain driver. Only the separately compiled library object
 * sees the preinclude; every libc call in this harness is the real operation. */
#ifndef _GNU_SOURCE
#define _GNU_SOURCE 1
#endif
#include "qfli_project_files.h"

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <inttypes.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>

#define INPUT_LIMIT 8192U
#define REPORT_LIMIT (1024U * 1024U)
#define LEDGER_LIMIT 128U

typedef enum { API_ROOT, API_ENTRY } api_kind;
typedef enum { OP_OPEN, OP_OPENAT, OP_FSTAT, OP_FCNTL, OP_CLOSE,
               OP_GETEUID, OP_COUNT } operation;
typedef enum { INJECT_NONE, INJECT_ERROR, INJECT_EINTR } injection;
typedef struct { operation op; size_t ordinal; injection kind; size_t hits; } fault;
typedef struct { int fd; int flags; size_t serial; struct stat metadata; } owned_fd;
typedef struct { int fd; int flags; int fd_flags; off_t offset; struct stat metadata; } snapshot;
typedef struct { qfli_project_files_result result; int fd; struct stat metadata;
                 int flags; int fd_flags; } outcome;

int qfli_project_test_open(const char *path, int flags, ...);
int qfli_project_test_openat(int parent, const char *path, int flags, ...);
int qfli_project_test_fstat(int descriptor, struct stat *metadata);
int qfli_project_test_fcntl(int descriptor, int command, ...);
int qfli_project_test_close(int descriptor);
uid_t qfli_project_test_geteuid(void);

static const char *const operation_names[] =
    {"open", "openat", "fstat", "fcntl", "close", "geteuid"};
static owned_fd descriptors[LEDGER_LIMIT];
static size_t descriptor_count;
static size_t next_serial;
static size_t calls[OP_COUNT];
static size_t acquisitions;
static size_t retirements;
static size_t leaf_opens;
static size_t events;
static api_kind current_api;
static int borrowed_fd = -1;
static int sentinel_fd = -1;
static fault faults[2];
static size_t primary_close_boundary;
static const char *metadata_change;
static const char *flags_change;
static int uid_change;
static const char *replace_path;
static const char *replace_with;
static struct stat replacement_source;
static struct stat replacement_target;

static _Noreturn void fatal(const char *message) {
    fprintf(stderr, "project-files harness: %s\n", message);
    exit(EXIT_FAILURE);
}

static int same_inode(const struct stat *left, const struct stat *right) {
    return left->st_dev == right->st_dev && left->st_ino == right->st_ino;
}

static size_t descriptor_index(int fd) {
    for (size_t index = 0; index < descriptor_count; ++index) {
        if (descriptors[index].fd == fd) return index;
    }
    return SIZE_MAX;
}

static snapshot snapshot_fd(int fd) {
    snapshot value;
    value.fd = fd;
    value.flags = fcntl(fd, F_GETFL);
    value.fd_flags = fcntl(fd, F_GETFD);
    value.offset = lseek(fd, 0, SEEK_CUR);
    if (value.flags < 0 || value.fd_flags < 0 || fstat(fd, &value.metadata) != 0) {
        fatal("cannot snapshot a real caller-owned descriptor");
    }
    return value;
}

static void unchanged(const snapshot *before) {
    snapshot after = snapshot_fd(before->fd);
    if (!same_inode(&before->metadata, &after.metadata) ||
        before->metadata.st_mode != after.metadata.st_mode ||
        before->metadata.st_uid != after.metadata.st_uid ||
        before->metadata.st_gid != after.metadata.st_gid ||
        before->metadata.st_size != after.metadata.st_size ||
        before->metadata.st_nlink != after.metadata.st_nlink ||
        before->flags != after.flags || before->fd_flags != after.fd_flags ||
        before->offset != after.offset) {
        fatal("library changed or closed a borrowed/retained/sentinel descriptor");
    }
}

static size_t actual_fd_count(void) {
    DIR *directory = opendir("/proc/self/fd");
    if (directory == NULL) fatal("cannot count actual process descriptors");
    size_t count = 0;
    struct dirent *entry;
    errno = 0;
    while ((entry = readdir(directory)) != NULL) {
        if (strcmp(entry->d_name, ".") != 0 && strcmp(entry->d_name, "..") != 0) ++count;
        errno = 0;
    }
    if (errno != 0 || closedir(directory) != 0) fatal("process descriptor count failed");
    return count;
}

static void clear_faults(void) {
    memset(faults, 0, sizeof(faults));
}

static void reset_observation(api_kind api) {
    if (descriptor_count != 0) fatal("a preceding library call leaked descriptors");
    memset(calls, 0, sizeof(calls));
    for (size_t index = 0; index < 2; ++index) faults[index].hits = 0;
    acquisitions = 0;
    retirements = 0;
    leaf_opens = 0;
    events = 0;
    primary_close_boundary = 0;
    current_api = api;
}

static injection observe(operation op) {
    ++calls[op];
    for (size_t index = 0; index < 2; ++index) {
        if (faults[index].kind != INJECT_NONE && faults[index].op == op &&
            faults[index].ordinal == calls[op]) {
            ++faults[index].hits;
            if (index == 0) primary_close_boundary = calls[OP_CLOSE];
            return faults[index].kind;
        }
    }
    return INJECT_NONE;
}

static int operation_error(operation op) {
    injection kind = observe(op);
    if (kind == INJECT_NONE) return 0;
    errno = kind == INJECT_EINTR ? EINTR : EIO;
    return 1;
}

static void acquired(int fd, int flags) {
    if (fd == borrowed_fd || fd == sentinel_fd || descriptor_index(fd) != SIZE_MAX ||
        descriptor_count == LEDGER_LIMIT || next_serial == SIZE_MAX) {
        fatal("duplicate/caller-owned descriptor entered the library acquisition ledger");
    }
    int actual_flags = fcntl(fd, F_GETFL);
    int fd_flags = fcntl(fd, F_GETFD);
    struct stat metadata;
    if (actual_flags < 0 || fd_flags < 0 || fstat(fd, &metadata) != 0 ||
        (flags & (O_NOFOLLOW | O_CLOEXEC)) != (O_NOFOLLOW | O_CLOEXEC) ||
        (actual_flags & O_NOFOLLOW) == 0 || (fd_flags & FD_CLOEXEC) == 0 ||
        (flags & O_ACCMODE) != O_RDONLY ||
        (flags & (O_CREAT | O_TRUNC | O_APPEND)) != 0) {
        fatal("acquisition lacks actual no-follow/read-only/CLOEXEC flags");
    }
    if ((flags & O_DIRECTORY) != 0) {
        if (!S_ISDIR(metadata.st_mode) || (actual_flags & O_DIRECTORY) == 0 ||
            ((actual_flags & O_PATH) != 0) != ((flags & O_PATH) != 0) ||
            (current_api == API_ENTRY && (flags & O_PATH) == 0)) {
            fatal("directory walk is not descriptor-bound O_PATH or readable final root");
        }
    } else if (current_api != API_ENTRY || (flags & O_PATH) != 0 ||
               (flags & O_NONBLOCK) == 0 || (actual_flags & O_NONBLOCK) == 0 ||
               ++leaf_opens != 1) {
        fatal("entry acquisition is reopened, blocking, or not read-only");
    }
    if (replace_path != NULL && same_inode(&metadata, &replacement_target)) {
        fatal("library acquired the outside replacement inode");
    }
    descriptors[descriptor_count++] = (owned_fd){fd, flags, ++next_serial, metadata};
    ++acquisitions;
}

int qfli_project_test_open(const char *path, int flags, ...) {
    if (current_api != API_ROOT || strcmp(path, "/") != 0 ||
        (flags & O_DIRECTORY) == 0 || (flags & O_ACCMODE) != O_RDONLY ||
        (flags & (O_CREAT | O_TRUNC | O_APPEND)) != 0) {
        fatal("library used an absolute pathname fallback or a writable open");
    }
    if (operation_error(OP_OPEN)) return -1;
    int fd = open(path, flags);
    if (fd >= 0) acquired(fd, flags);
    return fd;
}

int qfli_project_test_openat(int parent, const char *path, int flags, ...) {
    if ((descriptor_index(parent) == SIZE_MAX &&
         !(current_api == API_ENTRY && parent == borrowed_fd)) ||
        path[0] == '\0' || path[0] == '/' || strchr(path, '/') != NULL ||
        strcmp(path, ".") == 0 || strcmp(path, "..") == 0 ||
        (flags & O_ACCMODE) != O_RDONLY || (flags & (O_CREAT | O_TRUNC | O_APPEND)) != 0) {
        fatal("openat did not use one component below a live held descriptor");
    }
    if (operation_error(OP_OPENAT)) return -1;
    int fd = openat(parent, path, flags);
    if (fd >= 0) acquired(fd, flags);
    return fd;
}

static void replace_after_acquisition(void) {
    size_t length = strlen(replace_path);
    char *held = malloc(length + sizeof(".held"));
    if (held == NULL) fatal("test replacement path allocation");
    memcpy(held, replace_path, length);
    memcpy(held + length, ".held", sizeof(".held"));
    struct stat metadata;
    if (lstat(held, &metadata) == 0 || errno != ENOENT ||
        rename(replace_path, held) != 0 || symlink(replace_with, replace_path) != 0) {
        fatal("deterministic test pathname replacement failed");
    }
    free(held);
    ++events;
}

int qfli_project_test_fstat(int fd, struct stat *metadata) {
    size_t index = descriptor_index(fd);
    if (index == SIZE_MAX && !(current_api == API_ENTRY && fd == borrowed_fd)) {
        fatal("fstat touched an unowned descriptor other than the borrowed root");
    }
    if (operation_error(OP_FSTAT)) return -1;
    int result = fstat(fd, metadata);
    if (result != 0) return result;
    if (replace_path != NULL && events == 0 && same_inode(metadata, &replacement_source)) {
        replace_after_acquisition();
    }
    if (metadata_change != NULL && events == 0) {
        int root = current_api == API_ENTRY ? fd == borrowed_fd :
            index != SIZE_MAX && (descriptors[index].flags & O_DIRECTORY) != 0 &&
            (descriptors[index].flags & O_PATH) == 0;
        int file = index != SIZE_MAX && (descriptors[index].flags & O_DIRECTORY) == 0;
        int walk = index != SIZE_MAX && (descriptors[index].flags & O_PATH) != 0;
        if ((root && strcmp(metadata_change, "root-owner") == 0) ||
            (file && strcmp(metadata_change, "file-owner") == 0)) {
            metadata->st_uid ^= (uid_t)1;
            ++events;
        } else if ((root && strcmp(metadata_change, "root-type") == 0) ||
                   (file && strcmp(metadata_change, "file-type") == 0) ||
                   (walk && strcmp(metadata_change, "walk-type") == 0)) {
            metadata->st_mode = (metadata->st_mode & (mode_t)~S_IFMT) |
                (root || walk ? S_IFREG : S_IFDIR);
            ++events;
        }
    }
    return result;
}

int qfli_project_test_fcntl(int fd, int command, ...) {
    if (current_api != API_ENTRY || fd != borrowed_fd || command != F_GETFL) {
        fatal("library changed descriptor flags or queried a different descriptor");
    }
    if (operation_error(OP_FCNTL)) return -1;
    int flags = fcntl(fd, command);
    if (flags >= 0 && flags_change != NULL) {
        if (strcmp(flags_change, "write-only") == 0) flags = (flags & ~O_ACCMODE) | O_WRONLY;
        else if (strcmp(flags_change, "read-write") == 0) flags = (flags & ~O_ACCMODE) | O_RDWR;
        else fatal("unknown test-only F_GETFL change");
        ++events;
    }
    return flags;
}

int qfli_project_test_close(int fd) {
    injection kind = observe(OP_CLOSE);
    size_t index = descriptor_index(fd);
    if (index == SIZE_MAX) {
        fprintf(stderr, "project close: fd=%d ordinal=%zu acquisitions=%zu retirements=%zu live=[",
                fd, calls[OP_CLOSE], acquisitions, retirements);
        for (size_t item = 0; item < descriptor_count; ++item) {
            fprintf(stderr, "%s%d#%zu", item == 0 ? "" : ",",
                    descriptors[item].fd, descriptors[item].serial);
        }
        fputs("]\n", stderr);
        fatal("close retried a retired fd or closed a borrowed/caller-owned fd");
    }
    /* Retire ownership before the single real close. Linux may already have
     * released the number when close reports EIO/EINTR; it must not be retried. */
    --descriptor_count;
    descriptors[index] = descriptors[descriptor_count];
    ++retirements;
    if (close(fd) != 0) fatal("real test close failed unexpectedly");
    if (kind != INJECT_NONE) {
        errno = kind == INJECT_EINTR ? EINTR : EIO;
        return -1;
    }
    return 0;
}

uid_t qfli_project_test_geteuid(void) {
    (void)observe(OP_GETEUID);
    uid_t owner = geteuid();
    if (uid_change && calls[OP_GETEUID] > 1) {
        ++events;
        return owner ^ (uid_t)1;
    }
    return owner;
}

static const char *result_name(qfli_project_files_result result) {
    switch (result) {
        case QFLI_PROJECT_FILES_OK: return "OK";
        case QFLI_PROJECT_FILES_INVALID: return "INVALID";
        case QFLI_PROJECT_FILES_TOO_LARGE: return "TOO_LARGE";
        case QFLI_PROJECT_FILES_IO: return "IO";
    }
    fatal("unknown result enum");
}

static void caller_close(int fd) {
    if (fd < 0 || descriptor_index(fd) != SIZE_MAX || close(fd) != 0) {
        fatal("caller output close/lifetime invariant");
    }
}

static outcome execute(api_kind api, const unsigned char *input, size_t length) {
    size_t before = actual_fd_count();
    snapshot sentinel = snapshot_fd(sentinel_fd);
    snapshot borrowed = {0};
    int borrowed_live = borrowed_fd >= 0 && fcntl(borrowed_fd, F_GETFD) >= 0;
    if (borrowed_live) borrowed = snapshot_fd(borrowed_fd);
    unsigned char *copy = malloc(length == 0 ? 1 : length);
    if (copy == NULL) fatal("test input snapshot allocation");
    memcpy(copy, input, length);
    reset_observation(api);
    outcome value = {0};
    value.fd = sentinel_fd; /* A previous caller-owned output must not be closed. */
    value.result = api == API_ROOT ? qfli_project_root_open(input, length, &value.fd) :
        qfli_project_entry_open(borrowed_fd, input, length, &value.fd);
    (void)result_name(value.result);
    if (memcmp(copy, input, length) != 0) fatal("library modified borrowed input bytes");
    free(copy);
    unchanged(&sentinel);
    if (borrowed_live) unchanged(&borrowed);
    else if (borrowed_fd >= 0 && (fcntl(borrowed_fd, F_GETFD) != -1 || errno != EBADF)) {
        fatal("library revived or changed a closed borrowed descriptor");
    }
    if (value.result == QFLI_PROJECT_FILES_OK) {
        size_t index = descriptor_index(value.fd);
        value.flags = fcntl(value.fd, F_GETFL);
        value.fd_flags = fcntl(value.fd, F_GETFD);
        if (index == SIZE_MAX || descriptor_count != 1 || value.fd < 0 ||
            fstat(value.fd, &value.metadata) != 0 || value.metadata.st_uid != geteuid() ||
            (value.fd_flags & FD_CLOEXEC) == 0 || value.flags < 0 ||
            (value.flags & O_PATH) != 0 || (value.flags & O_ACCMODE) != O_RDONLY ||
            (api == API_ROOT && !S_ISDIR(value.metadata.st_mode)) ||
            (api == API_ENTRY && (!S_ISREG(value.metadata.st_mode) ||
                                 (value.flags & O_NONBLOCK) == 0 || leaf_opens != 1)) ||
            acquisitions != retirements + 1 || actual_fd_count() != before + 1) {
            fatal("published descriptor is not the sole owned readable safe inode");
        }
        --descriptor_count; /* Ownership transfers to the caller exactly once. */
        descriptors[index] = descriptors[descriptor_count];
    } else if (value.fd != -1 || descriptor_count != 0 ||
               acquisitions != retirements || actual_fd_count() != before) {
        fatal("failure published an fd, leaked a descriptor, or failed to retire ownership");
    }
    return value;
}

static unsigned char *file_bytes(int fd, size_t *length) {
    struct stat metadata;
    if (fstat(fd, &metadata) != 0 || !S_ISREG(metadata.st_mode) || metadata.st_size < 0 ||
        (uintmax_t)metadata.st_size > REPORT_LIMIT) fatal("test file exceeds reporter bound");
    *length = (size_t)metadata.st_size;
    unsigned char *data = malloc(*length + 1);
    if (data == NULL) fatal("test byte reporter allocation");
    size_t offset = 0;
    while (offset < *length + 1) {
        ssize_t count = pread(fd, data + offset, *length + 1 - offset, (off_t)offset);
        if (count < 0 && errno == EINTR) continue;
        if (count < 0) fatal("caller cannot read returned descriptor");
        if (count == 0) break;
        offset += (size_t)count;
    }
    if (offset != *length) fatal("reported file length changed or no exact EOF");
    return data;
}

static void expect_result(outcome value, qfli_project_files_result expected,
                          const struct stat *identity) {
    if (value.result != expected || (identity != NULL &&
        (value.result != QFLI_PROJECT_FILES_OK || !same_inode(&value.metadata, identity)))) {
        fprintf(stderr, "expected %s, got %s\n", result_name(expected), result_name(value.result));
        fatal("fault or repeated-call result/identity mismatch");
    }
    if (value.result == QFLI_PROJECT_FILES_OK) caller_close(value.fd);
}

static void retained(const snapshot *kept, size_t count, size_t actual_before) {
    for (size_t index = 0; index < count; ++index) unchanged(&kept[index]);
    if (actual_fd_count() != actual_before || descriptor_count != 0) {
        fatal("fault/repeated call changed actual process fd count");
    }
}

static void sweep(api_kind api, const unsigned char *input, size_t length,
                  const struct stat *identity, const snapshot *kept, size_t kept_count,
                  size_t *failures, size_t *interruptions, size_t *cleanups) {
    size_t before = actual_fd_count();
    clear_faults();
    expect_result(execute(api, input, length), QFLI_PROJECT_FILES_OK, identity);
    size_t observed[OP_COUNT];
    memcpy(observed, calls, sizeof(observed));
    if (observed[OP_OPENAT] == 0 || observed[OP_FSTAT] == 0 || observed[OP_CLOSE] == 0 ||
        (api == API_ROOT && observed[OP_OPEN] == 0) ||
        (api == API_ENTRY && (observed[OP_OPEN] != 0 || observed[OP_FCNTL] == 0))) {
        fatal("fault fixture does not exercise acquisition/metadata/cleanup operations");
    }
    for (operation op = OP_OPEN; op <= OP_CLOSE; ++op) {
        for (size_t ordinal = 1; ordinal <= observed[op]; ++ordinal) {
            clear_faults();
            faults[0] = (fault){op, ordinal, INJECT_ERROR, 0};
            expect_result(execute(api, input, length), QFLI_PROJECT_FILES_IO, NULL);
            if (faults[0].hits != 1) fatal("measured failure ordinal was not reached");
            size_t failure_closes = calls[OP_CLOSE];
            size_t first_cleanup = primary_close_boundary + 1;
            ++*failures;
            retained(kept, kept_count, before);
            /* Also fail every close observed on each acquisition/metadata error
             * path, with both EIO and EINTR, not just the successful-path closes. */
            if (op != OP_CLOSE) {
                for (size_t close_ordinal = first_cleanup; close_ordinal <= failure_closes; ++close_ordinal) {
                    for (injection kind = INJECT_ERROR; kind <= INJECT_EINTR; ++kind) {
                        clear_faults();
                        faults[0] = (fault){op, ordinal, INJECT_ERROR, 0};
                        faults[1] = (fault){OP_CLOSE, close_ordinal, kind, 0};
                        expect_result(execute(api, input, length), QFLI_PROJECT_FILES_IO, NULL);
                        if (faults[0].hits != 1 || faults[1].hits != 1) {
                            fatal("paired acquisition/cleanup error ordinal was not reached");
                        }
                        ++*cleanups;
                        retained(kept, kept_count, before);
                    }
                }
            }
            clear_faults();
            faults[0] = (fault){op, ordinal, INJECT_EINTR, 0};
            expect_result(execute(api, input, length),
                          op == OP_CLOSE ? QFLI_PROJECT_FILES_IO : QFLI_PROJECT_FILES_OK,
                          op == OP_CLOSE ? NULL : identity);
            if (faults[0].hits != 1) fatal("measured EINTR ordinal was not reached");
            ++*interruptions;
            retained(kept, kept_count, before);
        }
    }
    /* INVALID must turn into IO if any cleanup close fails. */
    clear_faults();
    metadata_change = api == API_ROOT ? "root-owner" : "file-owner";
    expect_result(execute(api, input, length), QFLI_PROJECT_FILES_INVALID, NULL);
    if (events != 1) fatal("invalid-metadata cleanup control did not run");
    size_t invalid_closes = calls[OP_CLOSE];
    for (size_t ordinal = 1; ordinal <= invalid_closes; ++ordinal) {
        for (injection kind = INJECT_ERROR; kind <= INJECT_EINTR; ++kind) {
            faults[0] = (fault){OP_CLOSE, ordinal, kind, 0};
            expect_result(execute(api, input, length), QFLI_PROJECT_FILES_IO, NULL);
            if (faults[0].hits != 1) fatal("invalid-result cleanup fault did not run");
            ++*cleanups;
            retained(kept, kept_count, before);
        }
    }
    metadata_change = NULL;
    clear_faults();
    retained(kept, kept_count, before);
    printf("\"%s\":{\"open\":%zu,\"openat\":%zu,\"fstat\":%zu,"
           "\"fcntl\":%zu,\"close\":%zu}", api == API_ROOT ? "root" : "entry",
           observed[OP_OPEN], observed[OP_OPENAT], observed[OP_FSTAT],
           observed[OP_FCNTL], observed[OP_CLOSE]);
}

static void self_check(const char *root, const unsigned char *entry, size_t length) {
    size_t initial = actual_fd_count();
    const unsigned char *root_bytes = (const unsigned char *)root;
    size_t root_length = strlen(root);
    clear_faults();
    outcome root_a = execute(API_ROOT, root_bytes, root_length);
    outcome root_b = execute(API_ROOT, root_bytes, root_length);
    if (root_a.result != QFLI_PROJECT_FILES_OK || root_b.result != QFLI_PROJECT_FILES_OK ||
        !same_inode(&root_a.metadata, &root_b.metadata)) fatal("cannot retain two real root fds");
    borrowed_fd = root_a.fd;
    outcome file_a = execute(API_ENTRY, entry, length);
    outcome file_b = execute(API_ENTRY, entry, length);
    if (file_a.result != QFLI_PROJECT_FILES_OK || file_b.result != QFLI_PROJECT_FILES_OK ||
        !same_inode(&file_a.metadata, &file_b.metadata)) fatal("cannot retain two real entry fds");
    size_t byte_length;
    unsigned char *bytes = file_bytes(file_a.fd, &byte_length);
    if (byte_length == 0) fatal("fault/lifetime fixture must contain real sentinel bytes");
    snapshot kept[] = {snapshot_fd(root_a.fd), snapshot_fd(root_b.fd),
                       snapshot_fd(file_a.fd), snapshot_fd(file_b.fd)};
    size_t baseline = actual_fd_count();
    size_t failures = 0;
    size_t interruptions = 0;
    size_t cleanups = 0;
    fputs("{\"self_check\":\"OK\",\"measured\":{", stdout);
    sweep(API_ROOT, root_bytes, root_length, &root_a.metadata, kept, 4,
          &failures, &interruptions, &cleanups);
    putchar(',');
    sweep(API_ENTRY, entry, length, &file_a.metadata, kept, 4,
          &failures, &interruptions, &cleanups);
    fputs("},", stdout);
    for (size_t iteration = 0; iteration < 64; ++iteration) {
        borrowed_fd = iteration % 2 == 0 ? root_a.fd : root_b.fd;
        expect_result(execute(API_ROOT, root_bytes, root_length),
                      QFLI_PROJECT_FILES_OK, &root_a.metadata);
        expect_result(execute(API_ENTRY, entry, length), QFLI_PROJECT_FILES_OK, &file_a.metadata);
        retained(kept, 4, baseline);
        size_t current_length;
        unsigned char *current = file_bytes(iteration % 2 == 0 ? file_a.fd : file_b.fd,
                                            &current_length);
        if (current_length != byte_length || memcmp(current, bytes, byte_length) != 0) {
            fatal("retained entry bytes changed across repeated independent calls");
        }
        free(current);
    }
    /* Returned files remain readable after closing their original root and
     * after unrelated returned descriptors are closed, in both file orders. */
    borrowed_fd = root_b.fd;
    caller_close(root_a.fd);
    for (size_t order = 0; order < 2; ++order) {
        if (order != 0) {
            file_a = execute(API_ENTRY, entry, length);
            file_b = execute(API_ENTRY, entry, length);
            if (file_a.result != QFLI_PROJECT_FILES_OK || file_b.result != QFLI_PROJECT_FILES_OK) {
                fatal("second independent output lifetime setup failed");
            }
        }
        int first = order == 0 ? file_a.fd : file_b.fd;
        int last = order == 0 ? file_b.fd : file_a.fd;
        caller_close(first);
        size_t current_length;
        unsigned char *current = file_bytes(last, &current_length);
        if (current_length != byte_length || memcmp(current, bytes, byte_length) != 0) {
            fatal("closing another fd/root changed a retained output file");
        }
        free(current);
        caller_close(last);
    }
    caller_close(root_b.fd);
    borrowed_fd = -1;
    free(bytes);
    if (descriptor_count != 0 || actual_fd_count() != initial) fatal("self-check leaked actual fds");
    printf("\"failure_ordinals\":%zu,\"eintr_ordinals\":%zu,\"cleanup_ordinals\":%zu,"
           "\"iterations\":64,\"outstanding\":0,\"fds\":0,\"borrowed_retained\":true}\n",
           failures, interruptions, cleanups);
}

static void argument_case(api_kind api, const unsigned char *input, size_t length,
                          int use_output, qfli_project_files_result expected) {
    size_t before = actual_fd_count();
    snapshot sentinel = snapshot_fd(sentinel_fd);
    snapshot root = snapshot_fd(borrowed_fd);
    reset_observation(api);
    int out = sentinel_fd;
    qfli_project_files_result result = api == API_ROOT ?
        qfli_project_root_open(input, length, use_output ? &out : NULL) :
        qfli_project_entry_open(borrowed_fd, input, length, use_output ? &out : NULL);
    if (result != expected || (use_output && out != -1) || descriptor_count != 0 ||
        acquisitions != 0 || actual_fd_count() != before) {
        fatal("invalid/null/oversized argument result or output clearing contract");
    }
    unchanged(&sentinel);
    unchanged(&root);
}

static void api_check(const char *root, const unsigned char *entry, size_t length) {
    borrowed_fd = open(root, O_RDONLY | O_DIRECTORY | O_CLOEXEC | O_NOFOLLOW);
    if (borrowed_fd < 0) fatal("API fixture root could not be opened by real libc");
    argument_case(API_ROOT, NULL, 0, 1, QFLI_PROJECT_FILES_INVALID);
    argument_case(API_ROOT, NULL, 1, 1, QFLI_PROJECT_FILES_INVALID);
    argument_case(API_ROOT, NULL, SIZE_MAX, 1, QFLI_PROJECT_FILES_INVALID);
    argument_case(API_ROOT, (const unsigned char *)root, 0, 1, QFLI_PROJECT_FILES_INVALID);
    argument_case(API_ROOT, (const unsigned char *)root, SIZE_MAX, 1, QFLI_PROJECT_FILES_TOO_LARGE);
    argument_case(API_ROOT, (const unsigned char *)root, strlen(root), 0, QFLI_PROJECT_FILES_INVALID);
    argument_case(API_ENTRY, NULL, 0, 1, QFLI_PROJECT_FILES_INVALID);
    argument_case(API_ENTRY, NULL, 1, 1, QFLI_PROJECT_FILES_INVALID);
    argument_case(API_ENTRY, NULL, SIZE_MAX, 1, QFLI_PROJECT_FILES_INVALID);
    argument_case(API_ENTRY, entry, 0, 1, QFLI_PROJECT_FILES_INVALID);
    argument_case(API_ENTRY, entry, SIZE_MAX, 1, QFLI_PROJECT_FILES_TOO_LARGE);
    argument_case(API_ENTRY, entry, length, 0, QFLI_PROJECT_FILES_INVALID);
    caller_close(borrowed_fd);
    borrowed_fd = -1;
    puts("{\"api_check\":\"OK\",\"outstanding\":0,\"fds\":0}");
}

static int borrow(const char *root, const char *kind) {
    int flags = O_RDONLY | O_CLOEXEC | O_NOFOLLOW;
    if (strcmp(kind, "negative") == 0) return -1;
    if (strcmp(kind, "opath") == 0) flags |= O_PATH | O_DIRECTORY;
    else if (strcmp(kind, "file-wo") == 0) flags |= O_WRONLY;
    else if (strcmp(kind, "file-rw") == 0) flags |= O_RDWR;
    else if (strcmp(kind, "fifo") == 0) flags |= O_NONBLOCK;
    else if (strcmp(kind, "directory") == 0 || strcmp(kind, "closed") == 0) flags |= O_DIRECTORY;
    else if (strcmp(kind, "file-ro") != 0) fatal("unknown test-only borrowed fd fixture");
    int fd = open(root, flags);
    if (fd < 0) fatal("cannot prepare real borrowed descriptor fixture");
    if (strcmp(kind, "closed") == 0 && close(fd) != 0) fatal("closed-fd fixture setup");
    return fd;
}

int main(int argc, char **argv) {
    if (geteuid() == 0) fatal("run this corpus as the actual non-root hosted Linux user");
    if (argc < 2) fatal("expected root, entry, self-check or api-check test scenario");
    size_t initial = actual_fd_count();
    sentinel_fd = open("/dev/null", O_RDONLY | O_CLOEXEC | O_NOFOLLOW);
    if (sentinel_fd < 0) fatal("cannot prepare caller-owned output sentinel");
    unsigned char *buffer = malloc(INPUT_LIMIT);
    if (buffer == NULL) fatal("test input allocation");
    size_t length = fread(buffer, 1, INPUT_LIMIT, stdin);
    if (ferror(stdin) || (length == INPUT_LIMIT && fgetc(stdin) != EOF)) fatal("test input bound");
    unsigned char *input = malloc(length == 0 ? 1 : length);
    if (input == NULL) fatal("exact-length input allocation");
    memcpy(input, buffer, length);
    free(buffer);
    if (strcmp(argv[1], "self-check") == 0 || strcmp(argv[1], "api-check") == 0) {
        if (argc != 3) fatal("check scenario requires an explicit root");
        if (strcmp(argv[1], "self-check") == 0) self_check(argv[2], input, length);
        else api_check(argv[2], input, length);
    } else {
        api_kind api;
        const char *root = NULL;
        const char *borrow_kind = "directory";
        int option;
        if (strcmp(argv[1], "root") == 0) {
            api = API_ROOT;
            option = 2;
        } else if (strcmp(argv[1], "entry") == 0 && argc >= 3) {
            api = API_ENTRY;
            root = argv[2];
            option = 3;
        } else fatal("unknown test-only scenario");
        while (option < argc) {
            if (strcmp(argv[option], "--borrow") == 0 && option + 1 < argc && api == API_ENTRY) {
                borrow_kind = argv[option + 1];
                option += 2;
            } else if (strcmp(argv[option], "--metadata") == 0 && option + 1 < argc) {
                metadata_change = argv[option + 1];
                option += 2;
            } else if (strcmp(argv[option], "--flags") == 0 && option + 1 < argc) {
                flags_change = argv[option + 1];
                option += 2;
            } else if (strcmp(argv[option], "--uid-change") == 0) {
                uid_change = 1;
                ++option;
            } else if (strcmp(argv[option], "--replace") == 0 && option + 2 < argc) {
                replace_path = argv[option + 1];
                replace_with = argv[option + 2];
                if (lstat(replace_path, &replacement_source) != 0 ||
                    lstat(replace_with, &replacement_target) != 0 ||
                    S_ISLNK(replacement_source.st_mode) || S_ISLNK(replacement_target.st_mode) ||
                    same_inode(&replacement_source, &replacement_target)) fatal("replacement fixture identity");
                option += 3;
            } else fatal("unknown or incomplete test-only option");
        }
        if (api == API_ENTRY) borrowed_fd = borrow(root, borrow_kind);
        int borrowed_live = borrowed_fd >= 0 && fcntl(borrowed_fd, F_GETFD) >= 0;
        size_t before = actual_fd_count();
        outcome value = execute(api, input, length);
        size_t bytes_length = 0;
        unsigned char *bytes = NULL;
        if (value.result == QFLI_PROJECT_FILES_OK && api == API_ENTRY) bytes = file_bytes(value.fd, &bytes_length);
        printf("{\"result\":\"%s\",\"published\":%s,\"device\":%ju,\"inode\":%ju,"
               "\"uid\":%ju,\"mode\":%ju,\"size\":%jd,\"flags\":%d,\"fd_flags\":%d,"
               "\"length\":%zu,\"hexbytes\":\"", result_name(value.result),
               value.result == QFLI_PROJECT_FILES_OK ? "true" : "false",
               (uintmax_t)value.metadata.st_dev, (uintmax_t)value.metadata.st_ino,
               (uintmax_t)value.metadata.st_uid, (uintmax_t)value.metadata.st_mode,
               (intmax_t)value.metadata.st_size, value.flags, value.fd_flags, bytes_length);
        static const char hex[] = "0123456789abcdef";
        for (size_t index = 0; index < bytes_length; ++index) {
            putchar(hex[bytes[index] >> 4]);
            putchar(hex[bytes[index] & 15U]);
        }
        free(bytes);
        if (value.result == QFLI_PROJECT_FILES_OK) caller_close(value.fd);
        if (actual_fd_count() != before) fatal("caller close did not restore process fd count");
        printf("\",\"leaf_opens\":%zu,\"acquisitions\":%zu,\"retirements\":%zu,"
               "\"events\":%zu,\"calls\":{", leaf_opens, acquisitions, retirements, events);
        for (operation op = OP_OPEN; op < OP_COUNT; ++op) {
            printf("%s\"%s\":%zu", op == OP_OPEN ? "" : ",", operation_names[op], calls[op]);
        }
        puts("},\"borrowed_retained\":true,\"outstanding\":0,\"fds\":0}");
        if (borrowed_live) caller_close(borrowed_fd);
        borrowed_fd = -1;
    }
    free(input);
    caller_close(sentinel_fd);
    sentinel_fd = -1;
    if (descriptor_count != 0 || actual_fd_count() != initial) fatal("harness leaked actual fds");
    return ferror(stdout) ? EXIT_FAILURE : EXIT_SUCCESS;
}
