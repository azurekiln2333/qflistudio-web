/* Hosted test-only API reporter and deterministic syscall interposer.
 * The library object alone sees the remapping header; this harness uses libc. */
#ifndef _GNU_SOURCE
#define _GNU_SOURCE 1
#endif
#include "qfli_output_dir.h"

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

#define FD_LEDGER_CAPACITY 4096U
#define ALLOCATION_LEDGER_CAPACITY 8U

typedef enum { OP_OPEN, OP_OPENAT, OP_FSTAT, OP_CLOSE, OP_GETEUID, OP_MALLOC,
               OP_FREE, OP_COUNT } operation;
typedef enum { FAULT_NONE, FAULT_ERROR, FAULT_EINTR } fault_kind;
typedef enum { META_NONE, META_OWNER, META_TYPE, META_MODE } metadata_fault;
typedef struct { int fd; int requested_flags; size_t serial; } owned_fd;
typedef struct { void *pointer; size_t size; } owned_allocation;
typedef struct { operation op; size_t ordinal; fault_kind kind; size_t hits; } fault_spec;
typedef struct {
    qfli_output_dir_result result;
    size_t calls[OP_COUNT];
    size_t acquisitions;
    size_t retirements;
    size_t allocations;
    size_t frees;
    size_t fd_ledger;
    size_t fd_count;
    size_t allocation_ledger;
    size_t primary_hits;
    size_t primary_close_boundary;
    size_t cleanup_hits;
    size_t replacement_count;
    dev_t replacement_device;
    ino_t replacement_inode;
    struct stat metadata;
    int flags;
    int fd_flags;
    int readable;
    int output_fd;
} call_result;

int qfli_output_dir_test_open(const char *path, int flags, ...);
int qfli_output_dir_test_openat(int parent, const char *path, int flags, ...);
int qfli_output_dir_test_fstat(int descriptor, struct stat *metadata);
int qfli_output_dir_test_close(int descriptor);
uid_t qfli_output_dir_test_geteuid(void);
void *qfli_output_dir_test_malloc(size_t size);
void qfli_output_dir_test_free(void *pointer);

static const char *const operation_names[OP_COUNT] = {
    "open", "openat", "fstat", "close", "geteuid", "malloc", "free"
};
static owned_fd fd_ledger[FD_LEDGER_CAPACITY];
static size_t fd_count;
static size_t next_fd_serial;
static owned_allocation allocation_ledger[ALLOCATION_LEDGER_CAPACITY];
static size_t allocation_count;
static size_t operation_calls[OP_COUNT];
static size_t acquisition_count;
static size_t retirement_count;
static size_t allocation_total;
static size_t free_total;
static fault_spec primary_fault;
static size_t primary_close_boundary;
static fault_spec cleanup_fault;
static int uid_changes_on_second_check;
static metadata_fault change_final_metadata;
static size_t metadata_change_count;
static const char *replace_component;
static const char *replace_path;
static const char *replace_target;
static size_t replacement_count;
static dev_t replacement_device;
static ino_t replacement_inode;

static _Noreturn void fail(const char *message) {
    fprintf(stderr, "output-dir harness: %s\n", message);
    exit(EXIT_FAILURE);
}

static size_t owned_fd_index(int descriptor) {
    for (size_t index = 0; index < fd_count; ++index) {
        if (fd_ledger[index].fd == descriptor) return index;
    }
    return SIZE_MAX;
}

static int same_inode(const struct stat *left, const struct stat *right) {
    return left->st_dev == right->st_dev && left->st_ino == right->st_ino;
}

static void acquire_fd(int descriptor, int requested_flags) {
    if (descriptor < 0 || owned_fd_index(descriptor) != SIZE_MAX ||
        fd_count == FD_LEDGER_CAPACITY || next_fd_serial == SIZE_MAX) {
        fail("invalid or duplicate library descriptor acquisition");
    }
    int actual_flags = fcntl(descriptor, F_GETFL);
    int descriptor_flags = fcntl(descriptor, F_GETFD);
    struct stat metadata;
    if (actual_flags < 0 || descriptor_flags < 0 || fstat(descriptor, &metadata) != 0 ||
        (requested_flags & (O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC)) !=
            (O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC) ||
        (descriptor_flags & FD_CLOEXEC) == 0 || (actual_flags & O_DIRECTORY) == 0) {
        fail("open did not acquire a no-follow CLOEXEC directory");
    }
    if ((requested_flags & O_PATH) != 0) {
        if ((actual_flags & O_PATH) == 0 || (requested_flags & O_ACCMODE) != O_RDONLY) {
            fail("intermediate descriptor is not O_PATH");
        }
    } else if ((actual_flags & O_PATH) != 0 ||
               (requested_flags & O_ACCMODE) != O_RDONLY ||
               (actual_flags & O_ACCMODE) != O_RDONLY) {
        fail("final descriptor is not a readable O_RDONLY directory");
    }
    fd_ledger[fd_count++] = (owned_fd){descriptor, requested_flags, ++next_fd_serial};
    ++acquisition_count;
}

static fault_kind observe(operation op) {
    ++operation_calls[op];
    if (primary_fault.kind != FAULT_NONE && primary_fault.op == op &&
        primary_fault.ordinal == operation_calls[op]) {
        primary_close_boundary = operation_calls[OP_CLOSE];
        ++primary_fault.hits;
        return primary_fault.kind;
    }
    if (cleanup_fault.kind != FAULT_NONE && cleanup_fault.op == op &&
        cleanup_fault.ordinal == operation_calls[op]) {
        ++cleanup_fault.hits;
        return cleanup_fault.kind;
    }
    return FAULT_NONE;
}

static int inject_error(operation op) {
    fault_kind kind = observe(op);
    if (kind == FAULT_NONE) return 0;
    errno = kind == FAULT_EINTR ? EINTR : EIO;
    return 1;
}

static void replace_path_after_open(const char *component, int descriptor) {
    if (replace_component == NULL || replacement_count != 0U ||
        strcmp(component, replace_component) != 0) return;
    if (replace_path == NULL || replace_target == NULL) fail("replacement paths are missing");
    struct stat metadata;
    if (fstat(descriptor, &metadata) != 0 || !S_ISDIR(metadata.st_mode)) {
        fail("replacement component is not an opened real directory");
    }
    size_t path_length = strlen(replace_path);
    static const char suffix[] = ".held";
    if (path_length > SIZE_MAX - sizeof(suffix)) fail("replacement path length overflow");
    char *held = malloc(path_length + sizeof(suffix));
    if (held == NULL) fail("replacement fixture allocation failed");
    memcpy(held, replace_path, path_length);
    memcpy(held + path_length, suffix, sizeof(suffix));
    struct stat existing;
    if (lstat(held, &existing) == 0 || errno != ENOENT ||
        rename(replace_path, held) != 0 || symlink(replace_target, replace_path) != 0) {
        free(held);
        fail("deterministic directory rename/symlink replacement failed");
    }
    free(held);
    replacement_device = metadata.st_dev;
    replacement_inode = metadata.st_ino;
    ++replacement_count;
}

int qfli_output_dir_test_open(const char *path, int flags, ...) {
    if (path == NULL || strcmp(path, "/") != 0 ||
        (flags != (O_PATH | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC) &&
         flags != (O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC))) {
        fail("open did not use the slash root and exact approved flags");
    }
    if (inject_error(OP_OPEN)) return -1;
    int descriptor = open(path, flags);
    if (descriptor >= 0) acquire_fd(descriptor, flags);
    return descriptor;
}

int qfli_output_dir_test_openat(int parent, const char *path, int flags, ...) {
    if (owned_fd_index(parent) == SIZE_MAX || path == NULL || path[0] == '\0' ||
        strchr(path, '/') != NULL || strcmp(path, ".") == 0 || strcmp(path, "..") == 0 ||
        (flags != (O_PATH | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC) &&
         flags != (O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC))) {
        fail("openat did not use one canonical child below a held directory");
    }
    if (inject_error(OP_OPENAT)) return -1;
    int descriptor = openat(parent, path, flags);
    if (descriptor >= 0) {
        acquire_fd(descriptor, flags);
        replace_path_after_open(path, descriptor);
    }
    return descriptor;
}

int qfli_output_dir_test_fstat(int descriptor, struct stat *metadata) {
    size_t index = owned_fd_index(descriptor);
    if (index == SIZE_MAX || metadata == NULL) {
        fail("fstat touched a descriptor outside the library ledger");
    }
    if (inject_error(OP_FSTAT)) return -1;
    if (fstat(descriptor, metadata) != 0) return -1;
    if ((fd_ledger[index].requested_flags & O_PATH) == 0 &&
        change_final_metadata != META_NONE && metadata_change_count == 0U) {
        switch (change_final_metadata) {
            case META_OWNER: metadata->st_uid ^= (uid_t)1U; break;
            case META_TYPE:
                metadata->st_mode = (metadata->st_mode & (mode_t)~S_IFMT) | S_IFREG;
                break;
            case META_MODE: metadata->st_mode ^= (mode_t)0100U; break;
            case META_NONE: break;
        }
        ++metadata_change_count;
    }
    return 0;
}

int qfli_output_dir_test_close(int descriptor) {
    fault_kind kind = observe(OP_CLOSE);
    size_t index = owned_fd_index(descriptor);
    if (index == SIZE_MAX) {
        fprintf(stderr, "output-dir close: fd=%d ordinal=%zu acquired=%zu retired=%zu live=[",
                descriptor, operation_calls[OP_CLOSE], acquisition_count, retirement_count);
        for (size_t item = 0; item < fd_count; ++item) {
            fprintf(stderr, "%s%d#%zu", item == 0U ? "" : ",", fd_ledger[item].fd,
                    fd_ledger[item].serial);
        }
        fputs("]\n", stderr);
        fail("close retried a retired descriptor or closed a caller-owned fd");
    }
    --fd_count;
    fd_ledger[index] = fd_ledger[fd_count];
    ++retirement_count;
    if (close(descriptor) != 0) fail("real Linux close unexpectedly failed");
    if (kind != FAULT_NONE) {
        errno = kind == FAULT_EINTR ? EINTR : EIO;
        return -1;
    }
    return 0;
}

uid_t qfli_output_dir_test_geteuid(void) {
    (void)observe(OP_GETEUID);
    uid_t actual = geteuid();
    if (uid_changes_on_second_check && operation_calls[OP_GETEUID] == 2U) {
        return actual ^ (uid_t)1U;
    }
    return actual;
}

void *qfli_output_dir_test_malloc(size_t size) {
    if (inject_error(OP_MALLOC)) return NULL;
    if (allocation_count == ALLOCATION_LEDGER_CAPACITY) fail("allocation ledger is full");
    void *pointer = malloc(size);
    if (pointer != NULL) {
        allocation_ledger[allocation_count++] = (owned_allocation){pointer, size};
        ++allocation_total;
    }
    return pointer;
}

void qfli_output_dir_test_free(void *pointer) {
    (void)observe(OP_FREE);
    if (pointer == NULL) return;
    for (size_t index = 0; index < allocation_count; ++index) {
        if (allocation_ledger[index].pointer == pointer) {
            --allocation_count;
            allocation_ledger[index] = allocation_ledger[allocation_count];
            ++free_total;
            free(pointer);
            return;
        }
    }
    fail("library freed an allocation it did not acquire");
}

static const char *result_name(qfli_output_dir_result result) {
    switch (result) {
        case QFLI_OUTPUT_DIR_OK: return "OK";
        case QFLI_OUTPUT_DIR_INVALID: return "INVALID";
        case QFLI_OUTPUT_DIR_NO_MEMORY: return "NO_MEMORY";
        case QFLI_OUTPUT_DIR_IO: return "IO";
    }
    fail("unknown qfli_output_dir_result");
}

static size_t process_fd_count(void) {
    DIR *directory = opendir("/proc/self/fd");
    if (directory == NULL) fail("cannot inspect actual process descriptor count");
    size_t count = 0U;
    struct dirent *entry;
    errno = 0;
    while ((entry = readdir(directory)) != NULL) {
        if (strcmp(entry->d_name, ".") != 0 && strcmp(entry->d_name, "..") != 0) ++count;
        errno = 0;
    }
    if (errno != 0 || closedir(directory) != 0) fail("actual process descriptor count failed");
    return count;
}

static void reset_observation(void) {
    if (fd_count != 0U || allocation_count != 0U) fail("previous call leaked ledger entries");
    memset(operation_calls, 0, sizeof(operation_calls));
    acquisition_count = 0U;
    retirement_count = 0U;
    allocation_total = 0U;
    free_total = 0U;
    primary_fault.hits = 0U;
    primary_close_boundary = 0U;
    cleanup_fault.hits = 0U;
    metadata_change_count = 0U;
}

static qfli_output_dir_result call_and_check_silence(const unsigned char *path,
                                                      size_t length, int *output) {
    if (fflush(NULL) != 0) fail("cannot flush test streams before library call");
    FILE *capture = tmpfile();
    if (capture == NULL) fail("cannot create bounded stdout silence capture");
    int saved_stdout = dup(STDOUT_FILENO);
    int capture_fd = fileno(capture);
    if (saved_stdout < 0 || capture_fd < 0 || dup2(capture_fd, STDOUT_FILENO) < 0) {
        fail("cannot redirect stdout for production silence assertion");
    }
    qfli_output_dir_result result = qfli_output_dir_open(path, length, output);
    if (fflush(NULL) != 0 || fseeko(capture, 0, SEEK_END) != 0) {
        fail("cannot flush/measure production stdout");
    }
    off_t written = ftello(capture);
    if (dup2(saved_stdout, STDOUT_FILENO) < 0 || close(saved_stdout) != 0 || fclose(capture) != 0) {
        fail("cannot restore stdout after production silence assertion");
    }
    if (written != 0) fail("production helper wrote to stdout");
    return result;
}

static void transfer_output_fd(int descriptor) {
    size_t index = owned_fd_index(descriptor);
    if (index == SIZE_MAX) fail("successful output is absent from the acquisition ledger");
    --fd_count;
    fd_ledger[index] = fd_ledger[fd_count];
}

static call_result invoke(const unsigned char *path, size_t length, int keep_output) {
    reset_observation();
    size_t input_allocation = length == 0U ? 1U : length;
    unsigned char *input_copy = malloc(input_allocation);
    if (input_copy == NULL) fail("input snapshot allocation failed");
    if (length != 0U) memcpy(input_copy, path, length);

    size_t process_fds_before = process_fd_count();
    int sentinel = open("/dev/null", O_RDONLY | O_CLOEXEC);
    if (sentinel < 0) fail("cannot open caller-owned output sentinel");
    int sentinel_flags = fcntl(sentinel, F_GETFL);
    int sentinel_fd_flags = fcntl(sentinel, F_GETFD);
    struct stat sentinel_before;
    if (sentinel_flags < 0 || sentinel_fd_flags < 0 || fstat(sentinel, &sentinel_before) != 0) {
        fail("cannot snapshot caller-owned output sentinel");
    }
    int output = sentinel;
    qfli_output_dir_result result = call_and_check_silence(path, length, &output);
    if (memcmp(input_copy, path, length) != 0) fail("library modified borrowed input bytes");
    free(input_copy);
    struct stat sentinel_after;
    if (fcntl(sentinel, F_GETFL) != sentinel_flags || fcntl(sentinel, F_GETFD) != sentinel_fd_flags ||
        fstat(sentinel, &sentinel_after) != 0 || !same_inode(&sentinel_before, &sentinel_after) ||
        sentinel_before.st_mode != sentinel_after.st_mode) {
        fail("library changed or closed the caller-owned output sentinel");
    }

    call_result value;
    memset(&value, 0, sizeof(value));
    value.result = result;
    value.output_fd = -1;
    if (result == QFLI_OUTPUT_DIR_OK) {
        if (output < 0 || fd_count != 1U || owned_fd_index(output) == SIZE_MAX ||
            acquisition_count != retirement_count + 1U || fstat(output, &value.metadata) != 0 ||
            !S_ISDIR(value.metadata.st_mode) || (value.metadata.st_mode & 07777U) != 0700U ||
            value.metadata.st_uid != geteuid()) {
            fail("success did not publish one owned exact-0700 directory descriptor");
        }
        value.flags = fcntl(output, F_GETFL);
        value.fd_flags = fcntl(output, F_GETFD);
        if (value.flags < 0 || value.fd_flags < 0 || (value.flags & O_PATH) != 0 ||
            (value.flags & O_ACCMODE) != O_RDONLY || (value.fd_flags & FD_CLOEXEC) == 0) {
            fail("output descriptor is not readable O_RDONLY|O_CLOEXEC");
        }
        int readable_fd = dup(output);
        if (readable_fd < 0) fail("cannot duplicate returned directory for read proof");
        DIR *readable = fdopendir(readable_fd);
        if (readable == NULL) {
            (void)close(readable_fd);
            fail("returned descriptor is not listable");
        }
        errno = 0;
        struct dirent *entry;
        while ((entry = readdir(readable)) != NULL) {
            if (strcmp(entry->d_name, ".") != 0 && strcmp(entry->d_name, "..") != 0) {
                break;
            }
        }
        if (errno != 0 || closedir(readable) != 0) {
            fail("output directory was not readable through the returned fd");
        }
        value.readable = 1;
        transfer_output_fd(output);
        value.output_fd = output;
        if (close(sentinel) != 0) fail("cannot close caller-owned sentinel");
        if (!keep_output) {
            if (close(output) != 0) fail("caller could not close returned descriptor");
            value.output_fd = -1;
        }
    } else {
        if (output != -1 || fd_count != 0U || acquisition_count != retirement_count) {
            fail("failure published a descriptor or leaked a library acquisition");
        }
        if (close(sentinel) != 0) fail("cannot close caller-owned sentinel");
    }

    if (allocation_count != 0U || allocation_total != free_total || fd_count != 0U) {
        fail("allocation or descriptor ownership ledger did not balance");
    }
    size_t expected_process_fds = process_fds_before + (keep_output && result == QFLI_OUTPUT_DIR_OK ? 1U : 0U);
    size_t process_fds_after = process_fd_count();
    if (process_fds_after != expected_process_fds) fail("actual process fd count differs from expected lifetime");
    memcpy(value.calls, operation_calls, sizeof(value.calls));
    value.acquisitions = acquisition_count;
    value.retirements = retirement_count;
    value.allocations = allocation_total;
    value.frees = free_total;
    value.fd_ledger = fd_count;
    value.fd_count = process_fds_after - expected_process_fds;
    value.allocation_ledger = allocation_count;
    value.primary_hits = primary_fault.hits;
    value.primary_close_boundary = primary_close_boundary;
    value.cleanup_hits = cleanup_fault.hits;
    value.replacement_count = replacement_count;
    value.replacement_device = replacement_device;
    value.replacement_inode = replacement_inode;
    return value;
}

static void emit_call(const call_result *value) {
    printf("{\"result\":\"%s\",\"device\":%ju,\"inode\":%ju,\"uid\":%ju,"
           "\"mode\":%ju,\"flags\":%d,\"fd_flags\":%d,\"readable\":%s,\"calls\":{",
           result_name(value->result), (uintmax_t)value->metadata.st_dev,
           (uintmax_t)value->metadata.st_ino, (uintmax_t)value->metadata.st_uid,
           (uintmax_t)value->metadata.st_mode, value->flags, value->fd_flags,
           value->readable ? "true" : "false");
    for (operation op = OP_OPEN; op < OP_COUNT; ++op) {
        printf("%s\"%s\":%zu", op == OP_OPEN ? "" : ",", operation_names[op],
               value->calls[op]);
    }
    printf("},\"acquisitions\":%zu,\"retirements\":%zu,\"allocations\":%zu,"
           "\"frees\":%zu,\"ledger\":%zu,\"fd_count\":%zu,\"allocation_ledger\":%zu,"
           "\"replacement_count\":%zu,\"replacement_device\":%ju,\"replacement_inode\":%ju,"
           "\"input_unchanged\":true}\n",
           value->acquisitions, value->retirements, value->allocations, value->frees,
           value->fd_ledger, value->fd_count, value->allocation_ledger,
           value->replacement_count, (uintmax_t)value->replacement_device,
           (uintmax_t)value->replacement_inode);
}

static int hex_digit(char byte) {
    if (byte >= '0' && byte <= '9') return byte - '0';
    if (byte >= 'a' && byte <= 'f') return byte - 'a' + 10;
    if (byte >= 'A' && byte <= 'F') return byte - 'A' + 10;
    return -1;
}

static unsigned char *decode_hex(const char *text, size_t *length) {
    size_t digits = strlen(text);
    if ((digits & 1U) != 0U || digits > SIZE_MAX / 2U) fail("hex argument length is invalid");
    *length = digits / 2U;
    unsigned char *bytes = malloc(*length == 0U ? 1U : *length);
    if (bytes == NULL) fail("hex argument allocation failed");
    for (size_t index = 0; index < *length; ++index) {
        int high = hex_digit(text[index * 2U]);
        int low = hex_digit(text[index * 2U + 1U]);
        if (high < 0 || low < 0) fail("hex argument contains a non-hex digit");
        bytes[index] = (unsigned char)((unsigned int)high * 16U + (unsigned int)low);
    }
    return bytes;
}

static operation parse_operation(const char *name) {
    for (operation op = OP_OPEN; op <= OP_MALLOC; ++op) {
        if (strcmp(name, operation_names[op]) == 0) return op;
    }
    fail("unknown fault-injection operation");
}

static size_t parse_ordinal(const char *text) {
    errno = 0;
    char *end = NULL;
    uintmax_t value = strtoumax(text, &end, 10);
    if (errno != 0 || end == text || *end != '\0' || value == 0U || value > SIZE_MAX) {
        fail("fault ordinal must be a positive size_t");
    }
    return (size_t)value;
}

static void configure_faults(operation op, size_t ordinal, fault_kind kind,
                             size_t cleanup_ordinal, fault_kind cleanup_kind) {
    primary_fault = (fault_spec){op, ordinal, kind, 0U};
    cleanup_fault = (fault_spec){OP_CLOSE, cleanup_ordinal, cleanup_kind, 0U};
}

static void clear_faults(void) {
    primary_fault = (fault_spec){OP_OPEN, 0U, FAULT_NONE, 0U};
    cleanup_fault = (fault_spec){OP_CLOSE, 0U, FAULT_NONE, 0U};
    uid_changes_on_second_check = 0;
    change_final_metadata = META_NONE;
    metadata_change_count = 0U;
    replace_component = NULL;
    replace_path = NULL;
    replace_target = NULL;
    replacement_count = 0U;
    replacement_device = 0;
    replacement_inode = 0;
}

static void require_result(const call_result *value, qfli_output_dir_result expected,
                           size_t primary_hits, size_t cleanup_hits) {
    if (value->result != expected || value->primary_hits != primary_hits ||
        value->cleanup_hits != cleanup_hits || value->fd_ledger != 0U ||
        value->allocation_ledger != 0U || value->fd_count != 0U) {
        fprintf(stderr, "expected %s, received %s, injected hits=%zu/%zu\n",
                result_name(expected), result_name(value->result), value->primary_hits,
                value->cleanup_hits);
        fail("fault case did not clear output or balance resource ledgers");
    }
}

static void require_ok_result(const call_result *value) {
    /* Zero injected hits: reaching an injected ordinal aborts before publication. */
    require_result(value, QFLI_OUTPUT_DIR_OK, 0U, 0U);
}

static size_t sweep_success(const unsigned char *path, size_t length,
                            size_t *failures, size_t *interruptions,
                            size_t *cleanup_failures, size_t measured[OP_COUNT]) {
    clear_faults();
    call_result baseline = invoke(path, length, 0);
    require_ok_result(&baseline);
    memcpy(measured, baseline.calls, sizeof(baseline.calls));
    if (measured[OP_OPEN] == 0U || measured[OP_OPENAT] == 0U ||
        measured[OP_FSTAT] == 0U || measured[OP_CLOSE] == 0U ||
        measured[OP_GETEUID] != 2U || measured[OP_MALLOC] != 1U || measured[OP_FREE] != 1U) {
        fail("successful path did not exercise all required wrappers");
    }

    size_t cleanup_candidates = 0U;
    for (operation op = OP_OPEN; op <= OP_MALLOC; ++op) {
        /* geteuid has no syscall failure result; exercise its changed value below. */
        if (op == OP_GETEUID) continue;
        for (size_t ordinal = 1U; ordinal <= measured[op]; ++ordinal) {
            configure_faults(op, ordinal, FAULT_ERROR, 0U, FAULT_NONE);
            call_result error = invoke(path, length, 0);
            qfli_output_dir_result expected = op == OP_MALLOC
                ? QFLI_OUTPUT_DIR_NO_MEMORY : QFLI_OUTPUT_DIR_IO;
            require_result(&error, expected, 1U, 0U);
            ++*failures;

            if (op == OP_OPEN || op == OP_OPENAT || op == OP_FSTAT || op == OP_CLOSE) {
                configure_faults(op, ordinal, FAULT_EINTR, 0U, FAULT_NONE);
                call_result interrupted = invoke(path, length, 0);
                require_result(&interrupted, op == OP_CLOSE ? QFLI_OUTPUT_DIR_IO : QFLI_OUTPUT_DIR_OK,
                               1U, 0U);
                ++*interruptions;
            }

            /* Measure closes on this failing path, then combine each with the
             * same primary failure. Never retry a retired close descriptor. */
            if (op != OP_CLOSE) {
                cleanup_candidates += error.calls[OP_CLOSE] - error.primary_close_boundary;
                for (size_t cleanup = error.primary_close_boundary + 1U;
                     cleanup <= error.calls[OP_CLOSE]; ++cleanup) {
                    for (fault_kind kind = FAULT_ERROR; kind <= FAULT_EINTR; ++kind) {
                        configure_faults(op, ordinal, FAULT_ERROR, cleanup, kind);
                        call_result paired = invoke(path, length, 0);
                        require_result(&paired, QFLI_OUTPUT_DIR_IO, 1U, 1U);
                        ++*cleanup_failures;
                    }
                }
            }
        }
    }

    clear_faults();
    uid_changes_on_second_check = 1;
    call_result changed_uid = invoke(path, length, 0);
    require_result(&changed_uid, QFLI_OUTPUT_DIR_INVALID, 0U, 0U);
    if (changed_uid.calls[OP_GETEUID] != 2U) fail("effective UID was not checked again before publication");
    clear_faults();

    for (metadata_fault mutation = META_OWNER; mutation <= META_MODE; ++mutation) {
        change_final_metadata = mutation;
        call_result invalid = invoke(path, length, 0);
        require_result(&invalid, QFLI_OUTPUT_DIR_INVALID, 0U, 0U);
        if (metadata_change_count != 1U) fail("final metadata fault did not reach the real held descriptor");
        change_final_metadata = META_NONE;
    }
    clear_faults();
    if (*cleanup_failures != 2U * cleanup_candidates) fail("paired cleanup sweep was incomplete");
    return measured[OP_OPEN] + measured[OP_OPENAT] + measured[OP_FSTAT] +
           measured[OP_CLOSE] + measured[OP_MALLOC];
}

static size_t sweep_invalid_cleanup(const unsigned char *path, size_t length,
                                    size_t *failures, size_t *interruptions,
                                    size_t *cleanup_failures, size_t measured[OP_COUNT]) {
    clear_faults();
    call_result baseline = invoke(path, length, 0);
    require_result(&baseline, QFLI_OUTPUT_DIR_INVALID, 0U, 0U);
    memcpy(measured, baseline.calls, sizeof(baseline.calls));
    if (measured[OP_CLOSE] == 0U) fail("invalid final mode did not acquire descriptors to clean up");
    for (size_t ordinal = 1U; ordinal <= measured[OP_CLOSE]; ++ordinal) {
        for (fault_kind kind = FAULT_ERROR; kind <= FAULT_EINTR; ++kind) {
            configure_faults(OP_CLOSE, ordinal, kind, 0U, FAULT_NONE);
            call_result failed = invoke(path, length, 0);
            require_result(&failed, QFLI_OUTPUT_DIR_IO, 1U, 0U);
            if (failed.calls[OP_CLOSE] < ordinal) fail("invalid cleanup close fault was not reached");
            if (kind == FAULT_ERROR) ++*failures;
            else ++*interruptions;
            ++*cleanup_failures;
        }
    }
    clear_faults();
    return measured[OP_CLOSE];
}

static void report_api_check(void) {
    clear_faults();
    static const unsigned char slash[] = "/";
    int sentinel = open("/dev/null", O_RDONLY | O_CLOEXEC);
    if (sentinel < 0) fail("cannot prepare API output sentinel");
    size_t process_before = process_fd_count();
    int output = sentinel;
    if (call_and_check_silence(NULL, 0U, &output) != QFLI_OUTPUT_DIR_INVALID || output != -1) {
        fail("null path/zero length argument contract");
    }
    output = sentinel;
    if (call_and_check_silence(NULL, 1U, &output) != QFLI_OUTPUT_DIR_INVALID || output != -1) {
        fail("null path/nonzero length argument contract");
    }
    output = sentinel;
    if (call_and_check_silence(NULL, SIZE_MAX, &output) != QFLI_OUTPUT_DIR_INVALID || output != -1) {
        fail("null path/SIZE_MAX argument contract");
    }
    output = sentinel;
    if (call_and_check_silence(slash, 0U, &output) != QFLI_OUTPUT_DIR_INVALID || output != -1) {
        fail("zero length argument contract");
    }
    output = sentinel;
    if (call_and_check_silence(slash, SIZE_MAX, &output) != QFLI_OUTPUT_DIR_INVALID || output != -1) {
        fail("SIZE_MAX path length contract");
    }
    if (call_and_check_silence(slash, 1U, NULL) != QFLI_OUTPUT_DIR_INVALID) {
        fail("null output argument contract");
    }
    if (fd_count != 0U || allocation_count != 0U || acquisition_count != 0U ||
        allocation_total != 0U || process_fd_count() != process_before ||
        fcntl(sentinel, F_GETFD) < 0) {
        fail("invalid API inputs caused an allocation, filesystem call or fd change");
    }
    if (close(sentinel) != 0) fail("cannot close API-check sentinel");
    puts("{\"api_check\":\"OK\",\"output_cleared\":true,\"ledger\":0,\"fd_count\":0,\"allocation_ledger\":0}");
}

static void report_repeat(const unsigned char *path, size_t length) {
    clear_faults();
    size_t baseline_fds = process_fd_count();
    call_result first = invoke(path, length, 1);
    require_result(&first, QFLI_OUTPUT_DIR_OK, 0U, 0U);
    struct stat identity;
    if (first.output_fd < 0 || fstat(first.output_fd, &identity) != 0) {
        fail("cannot retain first caller-owned output fd");
    }
    for (size_t iteration = 0; iteration < 64U; ++iteration) {
        call_result next = invoke(path, length, 1);
        require_result(&next, QFLI_OUTPUT_DIR_OK, 0U, 0U);
        struct stat current;
        if (next.output_fd < 0 || fstat(next.output_fd, &current) != 0 ||
            !same_inode(&identity, &current) || fcntl(first.output_fd, F_GETFD) < 0) {
            fail("repeated open lost the exact caller-owned inode");
        }
        if (close(next.output_fd) != 0 || fstat(first.output_fd, &current) != 0 ||
            !same_inode(&identity, &current)) {
            fail("closing another returned fd changed the retained output");
        }
    }
    call_result second = invoke(path, length, 1);
    require_result(&second, QFLI_OUTPUT_DIR_OK, 0U, 0U);
    struct stat current;
    if (second.output_fd < 0 || fstat(second.output_fd, &current) != 0 ||
        !same_inode(&identity, &current) || close(first.output_fd) != 0 ||
        fstat(second.output_fd, &current) != 0 || !same_inode(&identity, &current) ||
        close(second.output_fd) != 0 || process_fd_count() != baseline_fds) {
        fail("independent output descriptor close order/lifetime failed");
    }
    puts("{\"repeat_check\":\"OK\",\"iterations\":64,\"retained_inode\":true,"
         "\"ledger\":0,\"fd_count\":0,\"allocation_ledger\":0}");
}

static char *decode_text_argument(const char *hex) {
    size_t length;
    unsigned char *bytes = decode_hex(hex, &length);
    if (memchr(bytes, 0, length) != NULL || length == SIZE_MAX) {
        fail("replacement text must be a NUL-free byte string");
    }
    char *text = malloc(length + 1U);
    if (text == NULL) fail("replacement text allocation failed");
    memcpy(text, bytes, length);
    text[length] = '\0';
    free(bytes);
    return text;
}

static void report_failure_sweep(const unsigned char *path, size_t length, int invalid_cleanup) {
    size_t failures = 0U;
    size_t interruptions = 0U;
    size_t cleanup_failures = 0U;
    size_t measured = 0U;
    size_t expected_failures = 0U;
    size_t expected_interruptions = 0U;
    size_t baseline_calls[OP_COUNT];
    if (invalid_cleanup) {
        /* Error and EINTR both retire the fd once and return IO. */
        size_t closes = sweep_invalid_cleanup(path, length, &failures, &interruptions,
                                             &cleanup_failures, baseline_calls);
        measured = closes;
        expected_failures = closes;
        expected_interruptions = closes;
        if (cleanup_failures != 2U * closes) fail("invalid cleanup sweep was incomplete");
    } else {
        measured = sweep_success(path, length, &failures, &interruptions, &cleanup_failures,
                                 baseline_calls);
        expected_failures = measured;
        expected_interruptions = measured - baseline_calls[OP_MALLOC];
    }
    if (failures != expected_failures || interruptions != expected_interruptions) {
        fprintf(stderr, "sweep mismatch: failures %zu/%zu, eintr %zu/%zu\n",
                failures, expected_failures, interruptions, expected_interruptions);
        fail("sweep did not execute every measured failure, EINTR and cleanup ordinal");
    }
    printf("{\"sweep\":\"OK\",\"kind\":\"%s\",\"measured_operations\":%zu,"
           "\"failure_ordinals\":%zu,\"eintr_ordinals\":%zu,\"cleanup_failures\":%zu,"
           "\"uid_recheck\":%s,\"metadata_cases\":%u,\"ledger\":0,\"fd_count\":0,\"allocation_ledger\":0,\"baseline_calls\":{",
           invalid_cleanup ? "invalid-cleanup" : "success-path", measured, failures,
           interruptions, cleanup_failures, invalid_cleanup ? "false" : "true", invalid_cleanup ? 0U : 3U);
    for (operation op = OP_OPEN; op < OP_COUNT; ++op) {
        printf("%s\"%s\":%zu", op == OP_OPEN ? "" : ",", operation_names[op], baseline_calls[op]);
    }
    puts("}}");
}

int main(int argc, char **argv) {
    if (geteuid() == 0) fail("run the hosted filesystem corpus as a real non-root user");
    if (argc < 2) fail("scenario required: args, run, repeat, sweep or cleanup-sweep");
    if (strcmp(argv[1], "args") == 0) {
        if (argc != 2) fail("args scenario takes no arguments");
        report_api_check();
        return EXIT_SUCCESS;
    }
    if (argc < 3) fail("scenario requires a hex path argument");

    size_t path_length;
    unsigned char *path = decode_hex(argv[2], &path_length);
    if (strcmp(argv[1], "repeat") == 0) {
        if (argc != 3) fail("repeat scenario takes exactly one path");
        report_repeat(path, path_length);
    } else if (strcmp(argv[1], "sweep") == 0 || strcmp(argv[1], "cleanup-sweep") == 0) {
        if (argc != 3) fail("sweep scenario takes exactly one path");
        report_failure_sweep(path, path_length, strcmp(argv[1], "cleanup-sweep") == 0);
    } else if (strcmp(argv[1], "run") == 0) {
        clear_faults();
        int argument = 3;
        while (argument < argc) {
            if (strcmp(argv[argument], "--fault") == 0 && argument + 3 < argc) {
                operation op = parse_operation(argv[argument + 1]);
                size_t ordinal = parse_ordinal(argv[argument + 2]);
                fault_kind kind = strcmp(argv[argument + 3], "error") == 0 ? FAULT_ERROR :
                                  strcmp(argv[argument + 3], "eintr") == 0 ? FAULT_EINTR : FAULT_NONE;
                if (kind == FAULT_NONE) fail("fault kind must be error or eintr");
                configure_faults(op, ordinal, kind, 0U, FAULT_NONE);
                argument += 4;
            } else if (strcmp(argv[argument], "--uid-change") == 0) {
                uid_changes_on_second_check = 1;
                ++argument;
            } else if (strcmp(argv[argument], "--metadata") == 0 && argument + 1 < argc) {
                const char *kind = argv[argument + 1];
                change_final_metadata = strcmp(kind, "owner") == 0 ? META_OWNER :
                                        strcmp(kind, "type") == 0 ? META_TYPE :
                                        strcmp(kind, "mode") == 0 ? META_MODE : META_NONE;
                if (change_final_metadata == META_NONE) fail("metadata fault must be owner/type/mode");
                ++argument;
                ++argument;
            } else if (strcmp(argv[argument], "--replace") == 0 && argument + 3 < argc) {
                replace_component = decode_text_argument(argv[argument + 1]);
                replace_path = decode_text_argument(argv[argument + 2]);
                replace_target = decode_text_argument(argv[argument + 3]);
                argument += 4;
            } else {
                fail("unknown or incomplete run option");
            }
        }
        call_result result = invoke(path, path_length, 0);
        if (replace_component != NULL && replacement_count != 1U) {
            fail("replacement hook did not run exactly once");
        }
        if (change_final_metadata != META_NONE && metadata_change_count != 1U) {
            fail("metadata hook did not run exactly once");
        }
        emit_call(&result);
        free((void *)replace_component);
        free((void *)replace_path);
        free((void *)replace_target);
    } else {
        fail("unknown test scenario");
    }
    free(path);
    return EXIT_SUCCESS;
}
