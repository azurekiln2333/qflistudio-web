/* Test-only descriptor/byte reporter and fault injection, not a driver CLI. */
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include "qfli_request_files.h"

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>

#define MAX_BYTES 65536u

typedef enum { OP_OPEN, OP_OPENAT, OP_FSTAT, OP_READ, OP_CLOSE, OP_MALLOC,
               OP_GETEUID, OP_COUNT } operation;
typedef enum { INJECT_NONE, INJECT_ERROR, INJECT_EINTR } injection;
static const char *const operation_names[] =
    {"open", "openat", "fstat", "read", "close", "malloc", "geteuid"};

/* Only the library object sees syscall/allocator macro remapping. These
 * declarations are private to the test; the harness calls real libc below. */
int qfli_test_open(const char *path, int flags, ...);
int qfli_test_openat(int parent, const char *path, int flags, ...);
int qfli_test_fstat(int descriptor, struct stat *metadata);
ssize_t qfli_test_read(int descriptor, void *buffer, size_t count);
int qfli_test_close(int descriptor);
uid_t qfli_test_geteuid(void);
void *qfli_test_malloc(size_t size);
void qfli_test_free(void *pointer);

typedef struct { void *pointer; size_t size; size_t serial; } allocation;
static allocation blocks[128];
static size_t block_count;
static size_t block_serial;
static int descriptors[512];
static size_t descriptor_count;
static size_t calls[OP_COUNT];
static operation fault_operation;
static size_t fault_ordinal;
static injection fault_type;
static size_t fault_hits;
static size_t read_limit;
static size_t bytes_read;
static size_t leaf_opens;
static size_t file_stats;
static size_t parent_stats;
static size_t events;
static int leaf_fd = -1;
static int parent_fd = -1;
static const char *change_kind;
static const char *mutation_kind;
static const char *mutation_path;
static const char *replacement_path;
static int early_eof;
static int stream_growth;
static int uid_change;
static int initial_wrong_owner;

static int fail(const char *message) {
    fprintf(stderr, "request-files harness: %s\n", message);
    return 1;
}

static _Noreturn void fatal(const char *message) {
    (void)fail(message);
    exit(EXIT_FAILURE);
}

static injection observe(operation op) {
    ++calls[op];
    if (op == fault_operation && fault_ordinal != 0 && calls[op] == fault_ordinal) {
        ++fault_hits;
        return fault_type;
    }
    return INJECT_NONE;
}

static void reset_observation(void) {
    if (descriptor_count != 0) {
        fatal("previous library call leaked descriptors");
    }
    memset(calls, 0, sizeof(calls));
    fault_ordinal = 0;
    fault_type = INJECT_NONE;
    fault_hits = 0;
    read_limit = 0;
    bytes_read = 0;
    leaf_opens = 0;
    file_stats = 0;
    parent_stats = 0;
    events = 0;
    leaf_fd = -1;
    parent_fd = -1;
    change_kind = NULL;
    mutation_kind = NULL;
    replacement_path = NULL;
    early_eof = 0;
    stream_growth = 0;
    uid_change = 0;
    initial_wrong_owner = 0;
}

static size_t block_index(const void *pointer) {
    for (size_t index = 0; index < block_count; ++index) {
        if (blocks[index].pointer == pointer) {
            return index;
        }
    }
    return SIZE_MAX;
}

void *qfli_test_malloc(size_t size) {
    if (observe(OP_MALLOC) != INJECT_NONE) {
        errno = ENOMEM;
        return NULL;
    }
    void *pointer = malloc(size);
    if (pointer != NULL) {
        if (block_count == sizeof(blocks) / sizeof(blocks[0]) ||
            block_index(pointer) != SIZE_MAX || block_serial == SIZE_MAX) {
            fatal("test allocation ledger capacity or pointer invariant");
        }
        blocks[block_count++] = (allocation){pointer, size, ++block_serial};
    }
    return pointer;
}

void qfli_test_free(void *pointer) {
    if (pointer == NULL) {
        return;
    }
    size_t index = block_index(pointer);
    if (index == SIZE_MAX) {
        fatal("library freed an unknown or already-freed block");
    }
    --block_count;
    blocks[index] = blocks[block_count];
    free(pointer);
}

static size_t descriptor_index(int descriptor) {
    for (size_t index = 0; index < descriptor_count; ++index) {
        if (descriptors[index] == descriptor) {
            return index;
        }
    }
    return SIZE_MAX;
}

static void acquired(int descriptor, int flags, int parent) {
    if (descriptor_count == sizeof(descriptors) / sizeof(descriptors[0]) ||
        descriptor_index(descriptor) != SIZE_MAX) {
        fatal("test descriptor ledger capacity or duplicate descriptor");
    }
    if ((flags & (O_NOFOLLOW | O_CLOEXEC)) != (O_NOFOLLOW | O_CLOEXEC) ||
        (fcntl(descriptor, F_GETFD) & FD_CLOEXEC) == 0) {
        fatal("opened descriptor is not no-follow/close-on-exec");
    }
    if ((flags & O_DIRECTORY) != 0) {
        if ((flags & O_PATH) == 0) {
            fatal("directory acquisition did not use search-only O_PATH");
        }
    } else {
        if ((flags & O_ACCMODE) != O_RDONLY || (flags & O_NONBLOCK) == 0 ||
            (fcntl(descriptor, F_GETFL) & O_NONBLOCK) == 0 || ++leaf_opens != 1) {
            fatal("leaf was reopened or lacks read-only/nonblocking acquisition");
        }
        leaf_fd = descriptor;
        parent_fd = parent;
    }
    descriptors[descriptor_count++] = descriptor;
}

static int open_error(operation op) {
    injection injected = observe(op);
    if (injected != INJECT_NONE) {
        errno = injected == INJECT_EINTR ? EINTR : EIO;
        return 1;
    }
    return 0;
}

int qfli_test_open(const char *path, int flags, ...) {
    if (strcmp(path, "/") != 0 || (flags & O_DIRECTORY) == 0 ||
        (flags & (O_CREAT | O_TRUNC | O_WRONLY | O_RDWR)) != 0) {
        fatal("library used a pathname open outside the held root walk");
    }
    if (open_error(OP_OPEN)) {
        return -1;
    }
    int descriptor = open(path, flags);
    if (descriptor >= 0) {
        acquired(descriptor, flags, -1);
    }
    return descriptor;
}

int qfli_test_openat(int parent, const char *path, int flags, ...) {
    if (descriptor_index(parent) == SIZE_MAX || path[0] == '/' ||
        strchr(path, '/') != NULL || (flags & (O_CREAT | O_TRUNC | O_WRONLY | O_RDWR)) != 0) {
        fatal("openat did not use a held descriptor and one read-only component");
    }
    if (open_error(OP_OPENAT)) {
        return -1;
    }
    int descriptor = openat(parent, path, flags);
    if (descriptor >= 0) {
        acquired(descriptor, flags, parent);
    }
    return descriptor;
}

static void change_metadata(struct stat *metadata) {
    const char *field = strchr(change_kind, '-');
    if (field == NULL) {
        fatal("bad test-only metadata change selector");
    }
    ++field;
    if (strcmp(field, "uid") == 0) metadata->st_uid ^= (uid_t)1;
    else if (strcmp(field, "gid") == 0) metadata->st_gid ^= (gid_t)1;
    else if (strcmp(field, "mode") == 0) metadata->st_mode ^= (mode_t)0040;
    else if (strcmp(field, "inode") == 0) metadata->st_ino ^= (ino_t)1;
    else if (strcmp(field, "device") == 0) metadata->st_dev ^= (dev_t)1;
    else if (strcmp(field, "size") == 0) metadata->st_size += 1;
    else if (strcmp(field, "links") == 0) metadata->st_nlink += 1;
    else if (strcmp(field, "mtime") == 0) metadata->st_mtim.tv_nsec ^= 1L;
    else if (strcmp(field, "ctime") == 0) metadata->st_ctim.tv_nsec ^= 1L;
    else if (strcmp(field, "atime") == 0) metadata->st_atim.tv_nsec ^= 1L;
    else fatal("unknown test-only metadata change");
    ++events;
}

int qfli_test_fstat(int descriptor, struct stat *metadata) {
    if (descriptor_index(descriptor) == SIZE_MAX) {
        fatal("fstat used a descriptor not acquired by the library");
    }
    if (open_error(OP_FSTAT)) {
        return -1;
    }
    int result = fstat(descriptor, metadata);
    if (result != 0) {
        return result;
    }
    if (descriptor == leaf_fd) {
        ++file_stats;
        if (initial_wrong_owner && file_stats == 1) {
            metadata->st_uid ^= (uid_t)1;
            ++events;
        }
        if (stream_growth && file_stats == 1) {
            metadata->st_size = 0;
            ++events; /* Real file bytes still exceed the streamed cap. */
        }
        if (change_kind != NULL && strncmp(change_kind, "file-", 5) == 0 &&
            file_stats == 2) {
            change_metadata(metadata);
        }
    } else if (S_ISDIR(metadata->st_mode)) {
        if (parent_fd >= 0 && descriptor != parent_fd) {
            fatal("post-read metadata did not use the originally acquired parent");
        }
        ++parent_stats;
        if (change_kind != NULL && strncmp(change_kind, "parent-", 7) == 0 &&
            parent_stats == 2) {
            change_metadata(metadata);
        }
    }
    return result;
}

static char *with_suffix(const char *path, const char *suffix) {
    size_t length = strlen(path);
    size_t extra = strlen(suffix);
    char *result = malloc(length + extra + 1);
    if (result == NULL) {
        fatal("test mutation path allocation failed");
    }
    memcpy(result, path, length);
    memcpy(result + length, suffix, extra + 1);
    return result;
}

static void mutate_source(void) {
    if (strcmp(mutation_kind, "replace-leaf") == 0 ||
        strcmp(mutation_kind, "replace-parent") == 0) {
        char *source = with_suffix(mutation_path, "");
        if (strcmp(mutation_kind, "replace-parent") == 0) {
            char *separator = strrchr(source, '/');
            if (separator == NULL || separator == source) fatal("test parent path");
            *separator = '\0';
        }
        char *held = with_suffix(source, ".held");
        if (replacement_path == NULL || rename(source, held) != 0 ||
            symlink(replacement_path, source) != 0) {
            fatal("cannot replace the test pathname after safe acquisition");
        }
        free(held);
        free(source);
    } else {
        int writer = open(mutation_path, O_WRONLY | O_NOFOLLOW | O_CLOEXEC);
        struct stat before;
        struct stat original;
        if (writer < 0 || fstat(writer, &before) != 0 || fstat(leaf_fd, &original) != 0 ||
            before.st_dev != original.st_dev || before.st_ino != original.st_ino) {
            fatal("test mutation did not open the originally acquired inode");
        }
        if (strcmp(mutation_kind, "append") == 0) {
            if (lseek(writer, 0, SEEK_END) < 0 || write(writer, "new", 3) != 3)
                fatal("test append failed");
        } else if (strcmp(mutation_kind, "truncate") == 0) {
            if (ftruncate(writer, 0) != 0) fatal("test truncate failed");
        } else if (strcmp(mutation_kind, "overwrite") == 0) {
            const unsigned char byte = 0xfe;
            struct timespec times[2] = {{1, 123}, {1, 456}};
            if (pwrite(writer, &byte, 1, 0) != 1 || futimens(writer, times) != 0)
                fatal("test same-length overwrite/timestamp change failed");
        } else if (strcmp(mutation_kind, "chmod") == 0) {
            if (fchmod(writer, 0640) != 0) fatal("test chmod failed");
        } else {
            fatal("unknown test-only source mutation");
        }
        if (close(writer) != 0) fatal("test writer close failed");
    }
    ++events;
}

ssize_t qfli_test_read(int descriptor, void *buffer, size_t count) {
    if (descriptor != leaf_fd || descriptor_index(descriptor) == SIZE_MAX ||
        count > (size_t)MAX_BYTES + 1 - bytes_read) {
        fatal("read used another descriptor or exceeded the 65537-byte budget");
    }
    if (open_error(OP_READ)) {
        return -1;
    }
    if (mutation_kind != NULL && events == 0) {
        mutate_source();
    }
    if (early_eof && bytes_read != 0) {
        ++events;
        return 0;
    }
    if (read_limit != 0 && count > read_limit) {
        count = read_limit;
    }
    ssize_t result = read(descriptor, buffer, count);
    if (result > 0) {
        bytes_read += (size_t)result;
    }
    return result;
}

int qfli_test_close(int descriptor) {
    injection injected = observe(OP_CLOSE);
    size_t index = descriptor_index(descriptor);
    if (index == SIZE_MAX) {
        fprintf(stderr,
                "request-files close diagnostic: fd=%d close_ordinal=%zu "
                "open_calls=%zu openat_calls=%zu leaf_opens=%zu ledger=[",
                descriptor, calls[OP_CLOSE], calls[OP_OPEN],
                calls[OP_OPENAT], leaf_opens);
        for (size_t entry = 0; entry < descriptor_count; ++entry) {
            fprintf(stderr, "%s%d", entry == 0 ? "" : ",",
                    descriptors[entry]);
        }
        fputs("]\n", stderr);
        fatal("close retried or used an unowned descriptor");
    }
    --descriptor_count;
    descriptors[index] = descriptors[descriptor_count];
    int result = close(descriptor);
    if (result != 0) fatal("real test close failed unexpectedly");
    if (injected != INJECT_NONE) {
        /* Linux has retired the fd even when close reports EINTR/EIO. */
        errno = injected == INJECT_EINTR ? EINTR : EIO;
        return -1;
    }
    return result;
}

uid_t qfli_test_geteuid(void) {
    (void)observe(OP_GETEUID);
    uid_t owner = geteuid();
    if (uid_change && calls[OP_GETEUID] > 1) {
        ++events;
        return owner ^ (uid_t)1;
    }
    return owner;
}

static size_t actual_descriptor_count(void) {
    DIR *directory = opendir("/proc/self/fd");
    if (directory == NULL) fatal("cannot inspect this test process's descriptors");
    size_t count = 0;
    struct dirent *entry;
    while ((entry = readdir(directory)) != NULL) {
        if (strcmp(entry->d_name, ".") != 0 && strcmp(entry->d_name, "..") != 0) ++count;
    }
    if (closedir(directory) != 0) fatal("descriptor inspection close failed");
    return count;
}

static const char *result_name(qfli_files_result result) {
    switch (result) {
        case QFLI_FILES_OK: return "OK";
        case QFLI_FILES_INVALID: return "INVALID";
        case QFLI_FILES_TOO_LARGE: return "TOO_LARGE";
        case QFLI_FILES_NO_MEMORY: return "NO_MEMORY";
        case QFLI_FILES_IO: return "IO";
    }
    return NULL;
}

static int clean_resources(size_t actual_before) {
    return block_count == 0 && descriptor_count == 0 &&
           actual_descriptor_count() == actual_before
        ? 0 : fail("reader leaked a buffer or descriptor");
}

static int baseline_unchanged(const allocation *baseline, size_t count,
                               const qfli_request_bytes *kept,
                               const unsigned char *snapshot, size_t length,
                               size_t actual_before) {
    if (block_count != count || descriptor_count != 0 ||
        actual_descriptor_count() != actual_before || kept->length != length ||
        (length != 0 && memcmp(kept->data, snapshot, length) != 0)) {
        return fail("fault/read changed the retained bytes or leaked resources");
    }
    for (size_t index = 0; index < count; ++index) {
        size_t found = block_index(baseline[index].pointer);
        if (found == SIZE_MAX || blocks[found].size != baseline[index].size ||
            blocks[found].serial != baseline[index].serial) {
            return fail("fault/read released a retained allocation or leaked a replacement");
        }
    }
    return 0;
}

static int equal_bytes(const qfli_request_bytes *value, const unsigned char *expected,
                        size_t length) {
    return value->data != NULL && value->length == length &&
           (length == 0 || memcmp(value->data, expected, length) == 0);
}

static int self_check(const unsigned char *path, size_t length) {
    qfli_request_bytes kept = {0};
    qfli_request_bytes out = {0};
    size_t actual_before = actual_descriptor_count();
    reset_observation();
    if (qfli_request_read_owned(path, length, &kept) != QFLI_FILES_OK ||
        kept.data == NULL || kept.length == 0 || descriptor_count != 0) {
        qfli_request_bytes_release(&kept);
        return fail("cannot prepare a nonempty retained real request");
    }
    size_t kept_length = kept.length;
    unsigned char *snapshot = malloc(kept_length);
    allocation *baseline = malloc(block_count * sizeof(*baseline));
    if (snapshot == NULL || baseline == NULL) fatal("self-check snapshot allocation");
    memcpy(snapshot, kept.data, kept_length);
    size_t baseline_count = block_count;
    memcpy(baseline, blocks, baseline_count * sizeof(*baseline));
    size_t observed[OP_COUNT];
    reset_observation();
    if (qfli_request_read_owned(path, length, &out) != QFLI_FILES_OK ||
        !equal_bytes(&out, snapshot, kept_length) || leaf_opens != 1) {
        fatal("second successful read changed raw bytes");
    }
    memcpy(observed, calls, sizeof(observed));
    qfli_request_bytes_release(&out);
    if (baseline_unchanged(baseline, baseline_count, &kept, snapshot,
                           kept_length, actual_before) != 0) fatal("success baseline");
    size_t failures = 0;
    size_t interruptions = 0;
    for (operation op = OP_OPEN; op <= OP_MALLOC; ++op) {
        for (size_t ordinal = 1; ordinal <= observed[op]; ++ordinal) {
            reset_observation();
            fault_operation = op;
            fault_ordinal = ordinal;
            fault_type = INJECT_ERROR;
            out = kept; /* The function must clear, not free, a prior result. */
            qfli_files_result result = qfli_request_read_owned(path, length, &out);
            fault_ordinal = 0;
            qfli_files_result expected = op == OP_MALLOC ? QFLI_FILES_NO_MEMORY : QFLI_FILES_IO;
            if (result != expected || fault_hits != 1 || out.data != NULL || out.length != 0 ||
                baseline_unchanged(baseline, baseline_count, &kept, snapshot,
                                   kept_length, actual_before) != 0) {
                fprintf(stderr, "failure injection %s ordinal %zu\n", operation_names[op], ordinal);
                fatal("syscall/allocation fault result or cleanup mismatch");
            }
            ++failures;
        }
    }
    for (operation op = OP_OPEN; op <= OP_CLOSE; ++op) {
        for (size_t ordinal = 1; ordinal <= observed[op]; ++ordinal) {
            reset_observation();
            fault_operation = op;
            fault_ordinal = ordinal;
            fault_type = INJECT_EINTR;
            qfli_files_result result = qfli_request_read_owned(path, length, &out);
            fault_ordinal = 0;
            int ok = op == OP_CLOSE
                ? result == QFLI_FILES_IO && out.data == NULL && out.length == 0
                : result == QFLI_FILES_OK && equal_bytes(&out, snapshot, kept_length);
            if (!ok || fault_hits != 1) {
                fprintf(stderr, "EINTR injection %s ordinal %zu\n", operation_names[op], ordinal);
                fatal("EINTR retry/retirement contract");
            }
            qfli_request_bytes_release(&out);
            if (baseline_unchanged(baseline, baseline_count, &kept, snapshot,
                                   kept_length, actual_before) != 0) fatal("EINTR cleanup");
            ++interruptions;
        }
    }
    reset_observation();
    read_limit = 7;
    if (qfli_request_read_owned(path, length, &out) != QFLI_FILES_OK ||
        !equal_bytes(&out, snapshot, kept_length) || calls[OP_READ] <= observed[OP_READ]) {
        fatal("deterministic real short reads changed the request");
    }
    qfli_request_bytes_release(&out);
    if (baseline_unchanged(baseline, baseline_count, &kept, snapshot,
                           kept_length, actual_before) != 0) fatal("short-read cleanup");
    for (size_t iteration = 0; iteration < 64; ++iteration) {
        reset_observation();
        if (qfli_request_read_owned(path, length, &out) != QFLI_FILES_OK ||
            !equal_bytes(&out, snapshot, kept_length)) fatal("repeated real read failed");
        qfli_request_bytes_release(&out);
        qfli_request_bytes_release(&out);
        if (out.data != NULL || out.length != 0 ||
            baseline_unchanged(baseline, baseline_count, &kept, snapshot,
                               kept_length, actual_before) != 0) fatal("repeated release");
    }
    reset_observation();
    qfli_request_bytes_release(NULL);
    qfli_request_bytes_release(&kept);
    qfli_request_bytes_release(&kept);
    free(snapshot);
    free(baseline);
    if (clean_resources(actual_before) != 0) return 1;
    printf("{\"self_check\":\"OK\",\"failure_ordinals\":%zu,\"eintr_ordinals\":%zu,"
           "\"iterations\":64,\"outstanding\":0,\"fds\":0}\n", failures, interruptions);
    return ferror(stdout) ? fail("stdout error") : 0;
}

static int api_check(const unsigned char *path, size_t length) {
    size_t actual_before = actual_descriptor_count();
    qfli_request_bytes kept = {0};
    qfli_request_bytes out = {0};
    qfli_request_bytes_release(NULL);
    qfli_request_bytes_release(&out);
    qfli_request_bytes_release(&out);
    reset_observation();
    if (qfli_request_read_owned(path, length, NULL) != QFLI_FILES_INVALID ||
        qfli_request_read_owned(path, length, &kept) != QFLI_FILES_OK ||
        kept.data == NULL || kept.length == 0) {
        fatal("cannot prepare invalid-argument output sentinel");
    }
    size_t kept_length = kept.length;
    unsigned char *snapshot = malloc(kept_length);
    if (snapshot == NULL) fatal("invalid-argument snapshot allocation");
    memcpy(snapshot, kept.data, kept_length);
    for (size_t argument = 0; argument < 3; ++argument) {
        out = kept;
        const unsigned char *bad_path = argument == 2 ? (const unsigned char *)"/" : NULL;
        size_t bad_length = argument == 2 ? SIZE_MAX : argument;
        if (qfli_request_read_owned(bad_path, bad_length, &out) != QFLI_FILES_INVALID ||
            out.data != NULL || out.length != 0 ||
            !equal_bytes(&kept, snapshot, kept_length)) {
            fatal("invalid arguments did not clear output/preserve prior caller ownership");
        }
    }
    free(snapshot);
    qfli_request_bytes_release(&kept);
    if (clean_resources(actual_before) != 0) return 1;
    puts("{\"api_check\":\"OK\"}");
    return 0;
}

int main(int argc, char **argv) {
    if (geteuid() == 0) return fail("run the reader corpus as the real non-root hosted user");
    unsigned char *input = malloc(MAX_BYTES);
    if (input == NULL) return fail("test path allocation");
    size_t length = fread(input, 1, MAX_BYTES, stdin);
    if (ferror(stdin) || (length == MAX_BYTES && fgetc(stdin) != EOF)) fatal("test path input bound");
    unsigned char *path = malloc(length == 0 ? 1 : length);
    char *terminated = malloc(length + 1);
    if (path == NULL || terminated == NULL) fatal("exact test path allocation");
    memcpy(path, input, length);
    memcpy(terminated, input, length);
    terminated[length] = '\0';
    free(input);
    mutation_path = terminated;
    if (argc == 2 && strcmp(argv[1], "--self-check") == 0) {
        int result = self_check(path, length);
        free(path);
        free(terminated);
        return result;
    }
    if (argc == 2 && strcmp(argv[1], "--api-check") == 0) {
        int result = api_check(path, length);
        free(path);
        free(terminated);
        return result;
    }
    size_t actual_before = actual_descriptor_count();
    reset_observation();
    if (argc == 3 && strcmp(argv[1], "--change") == 0) change_kind = argv[2];
    else if (argc == 3 && strcmp(argv[1], "--mutate") == 0) mutation_kind = argv[2];
    else if (argc == 3 && (strcmp(argv[1], "--replace-leaf") == 0 ||
                           strcmp(argv[1], "--replace-parent") == 0)) {
        mutation_kind = argv[1] + 2;
        replacement_path = argv[2];
    } else if (argc == 2 && strcmp(argv[1], "--early-eof") == 0) {
        early_eof = 1;
        read_limit = 7;
    } else if (argc == 2 && strcmp(argv[1], "--stream-growth") == 0) stream_growth = 1;
    else if (argc == 2 && strcmp(argv[1], "--uid-change") == 0) uid_change = 1;
    else if (argc == 2 && strcmp(argv[1], "--initial-owner") == 0) initial_wrong_owner = 1;
    else if (argc != 1) fatal("unknown test-only scenario");
    qfli_request_bytes out = {0};
    qfli_files_result result = qfli_request_read_owned(path, length, &out);
    free(path);
    const char *name = result_name(result);
    if (name == NULL || (result == QFLI_FILES_OK && out.data == NULL) ||
        (result != QFLI_FILES_OK && (out.data != NULL || out.length != 0)) ||
        out.length > MAX_BYTES || descriptor_count != 0 ||
        actual_descriptor_count() != actual_before) fatal("result/output/descriptor invariant");
    printf("{\"result\":\"%s\",\"length\":%zu,\"hexbytes\":\"", name, out.length);
    static const char hex[] = "0123456789abcdef";
    for (size_t index = 0; index < out.length; ++index) {
        putchar(hex[out.data[index] >> 4]);
        putchar(hex[out.data[index] & 15u]);
    }
    qfli_request_bytes_release(&out);
    qfli_request_bytes_release(&out);
    if (out.data != NULL || out.length != 0 || clean_resources(actual_before) != 0) return 1;
    printf("\",\"read_calls\":%zu,\"bytes_read\":%zu,\"leaf_opens\":%zu,\"events\":%zu,"
           "\"outstanding\":0,\"fds\":0}\n", calls[OP_READ], bytes_read, leaf_opens, events);
    free(terminated);
    return ferror(stdout) ? fail("stdout error") : 0;
}
