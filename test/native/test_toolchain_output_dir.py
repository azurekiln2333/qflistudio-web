#!/usr/bin/env python3
"""Real non-root hosted filesystem tests for the silent output-directory API."""

import fcntl
import hashlib
import json
import os
from pathlib import Path
import stat
import subprocess
import sys


PAYLOAD = b"existing output remains untouched\x00\xff\x80\r\n" + bytes(range(256))
DIRECTORY_FLAGS = os.O_RDONLY | os.O_DIRECTORY | os.O_CLOEXEC | os.O_NOFOLLOW


def require(condition, message):
    if not condition:
        raise AssertionError(message)


def run_harness(binary, scenario, path=None, arguments=(), timeout=8):
    command = [str(binary), scenario]
    if path is not None:
        command.append(os.fsencode(path).hex())
    command.extend(str(argument) for argument in arguments)
    try:
        completed = subprocess.run(command, stdin=subprocess.DEVNULL,
                                   stdout=subprocess.PIPE, stderr=subprocess.PIPE,
                                   timeout=timeout, check=False)
    except subprocess.TimeoutExpired as error:
        raise AssertionError(f"bounded harness timed out: {scenario}, {path!r}") from error
    require(completed.returncode == 0,
            f"harness exited {completed.returncode}: {completed.stderr[-4000:]!r}")
    require(not completed.stderr, f"unexpected harness diagnostics: {completed.stderr[-4000:]!r}")
    require(len(completed.stdout) <= 16 * 1024, "harness report exceeds 16 KiB")
    try:
        report = json.loads(completed.stdout)
    except (UnicodeDecodeError, json.JSONDecodeError) as error:
        raise AssertionError(f"harness did not emit one JSON report: {completed.stdout!r}") from error
    require(report.get("fd_count") == 0 and report.get("ledger") == 0 and
            report.get("allocation_ledger") == 0,
            f"descriptor/allocation cleanup ledger is not empty: {report}")
    return report


def directory_at(parent_fd, name, mode=0o700):
    os.mkdir(name, 0o700, dir_fd=parent_fd)
    descriptor = os.open(name, DIRECTORY_FLAGS, dir_fd=parent_fd)
    os.fchmod(descriptor, mode)
    return descriptor


def write_file_at(parent_fd, name, contents=PAYLOAD):
    descriptor = os.open(name, os.O_WRONLY | os.O_CREAT | os.O_EXCL | os.O_CLOEXEC,
                         0o600, dir_fd=parent_fd)
    with os.fdopen(descriptor, "wb") as stream:
        stream.write(contents)
        stream.flush()
        os.fchmod(stream.fileno(), 0o600)
    return os.stat(name, dir_fd=parent_fd, follow_symlinks=False)


def create_directory(parent_fd, name, mode=0o700, with_payload=True):
    descriptor = directory_at(parent_fd, name)
    try:
        if with_payload:
            write_file_at(descriptor, "sentinel.bin")
        os.fchmod(descriptor, mode)
        metadata = os.fstat(descriptor)
        require(stat.S_IMODE(metadata.st_mode) == mode,
                f"actual directory mode mismatch: requested {mode:o}, got {metadata.st_mode & 0o7777:o}")
        return metadata
    finally:
        os.close(descriptor)


def tree_snapshot(root):
    """Fingerprint an owned readable fixture tree without comparing atime."""
    root = Path(root)
    result = {}

    def visit(path, relative):
        metadata = os.lstat(path)
        item = [metadata.st_dev, metadata.st_ino, metadata.st_mode,
                metadata.st_uid, metadata.st_gid, metadata.st_nlink,
                metadata.st_size, metadata.st_mtime_ns, metadata.st_ctime_ns]
        if stat.S_ISREG(metadata.st_mode):
            with open(path, "rb") as stream:
                item.append(hashlib.sha256(stream.read()).hexdigest())
        elif stat.S_ISLNK(metadata.st_mode):
            item.append(os.readlink(path))
        result[relative] = tuple(item)
        if stat.S_ISDIR(metadata.st_mode):
            for name in sorted(os.listdir(path)):
                visit(path / name, relative + "/" + name)

    visit(root, ".")
    return result


def stable_expect(binary, path, expected, identity=None, contents=True, arguments=(), tree=None):
    before = tree_snapshot(tree) if tree is not None else None
    report = run_harness(binary, "run", path, arguments)
    require(report.get("result") == expected, f"expected {expected} for {path!r}: {report}")
    if expected == "OK":
        require(identity is not None, "positive output fixture requires independent fstat identity")
        require((report.get("device"), report.get("inode"), report.get("uid"), report.get("mode")) ==
                (identity.st_dev, identity.st_ino, identity.st_uid, identity.st_mode),
                f"returned fd does not retain the expected directory inode/owner/mode: {report}")
        require(report.get("uid") == os.geteuid() and stat.S_ISDIR(report["mode"]) and
                stat.S_IMODE(report["mode"]) == 0o700,
                f"successful output is not a caller-owned exact-0700 directory: {report}")
        require(report.get("flags", -1) >= 0 and
                report["flags"] & os.O_ACCMODE == os.O_RDONLY and
                not report["flags"] & getattr(os, "O_PATH", 0) and
                report["fd_flags"] & fcntl.FD_CLOEXEC and report.get("readable") is True,
                f"returned fd is not readable O_RDONLY|O_CLOEXEC: {report}")
        require(report["acquisitions"] == report["retirements"] + 1 and
                report["allocations"] == report["frees"] == 1,
                f"success ownership or path-copy accounting: {report}")
        require(all(report["calls"][name] > 0 for name in ("malloc", "free", "geteuid", "fstat")),
                f"expected actual library API calls were not observed: {report}")
    else:
        require(report.get("acquisitions") == report.get("retirements") and
                report.get("allocations") == report.get("frees") and
                report.get("allocation_ledger") == 0,
                f"failed call leaked an fd or path allocation: {report}")
    if before is not None:
        require(tree_snapshot(tree) == before,
                f"opener changed source metadata/content or created entries in {tree}")
    return report


def lexical_cases(binary, fixtures):
    invalid = [b"", b"relative", b".", b"..", b"/.", b"/..", b"//", b"//tmp",
               b"/tmp//child", b"/tmp/child/", b"/tmp/./child", b"/tmp/../child",
               b"/tmp/child\x00", b"/tmp/child\x00ignored"]
    for raw in invalid:
        report = run_harness(binary, "run", raw)
        require(report.get("result") == "INVALID" and report["acquisitions"] == 0 and
                report["allocations"] == report["frees"] == 0 and
                all(count == 0 for count in report["calls"].values()),
                f"noncanonical path reached allocation/filesystem operations: {raw!r}: {report}")

    api_check = run_harness(binary, "args")
    require(api_check == {"api_check": "OK", "output_cleared": True,
                          "ledger": 0, "fd_count": 0, "allocation_ledger": 0},
            f"null/length/output API matrix: {api_check}")

    slash = run_harness(binary, "run", b"/")
    require(slash.get("result") == "INVALID" and slash["calls"]["open"] > 0 and
            slash["calls"]["fstat"] > 0 and slash["acquisitions"] > 0,
            f"canonical slash must undergo real final metadata checks: {slash}")
    print("PASS: canonical absolute spelling, repeated/trailing/dot/NUL rejection, null API and checked slash",
          flush=True)


def spelling_and_long_paths(binary, fixtures):
    root_fd = os.open(fixtures, DIRECTORY_FLAGS)
    try:
        names = [b"with spaces", "Unicode-中文-😀".encode(), b"colon:name",
                 b"back\\slash", b"control-\x01-tab\t-line\n-del\x7f"]
        for index, name in enumerate(names):
            parent = directory_at(root_fd, b"spelling-" + str(index).encode())
            try:
                target = directory_at(parent, name)
                try:
                    write_file_at(target, b"sentinel.bin", PAYLOAD + bytes([index]))
                    os.fchmod(target, 0o700)
                    identity = os.fstat(target)
                    relative_path = os.fsencode(fixtures) + b"/spelling-" + str(index).encode() + b"/" + name
                    before = tree_snapshot(Path(os.fsdecode(relative_path.rsplit(b"/", 1)[0])))
                    report = run_harness(binary, "run", relative_path)
                    require(report.get("result") == "OK" and
                            (report["device"], report["inode"]) == (identity.st_dev, identity.st_ino) and
                            report.get("readable") is True,
                            f"valid byte spelling did not preserve actual directory: {relative_path!r}: {report}")
                    require(tree_snapshot(Path(os.fsdecode(relative_path.rsplit(b"/", 1)[0]))) == before,
                            f"valid spelling call mutated existing output {name!r}")
                finally:
                    os.close(target)
            finally:
                os.close(parent)

        deep_fd = os.dup(root_fd)
        deep_path = os.fsencode(fixtures)
        for index in range(70):
            name = b"d"
            child = directory_at(deep_fd, name)
            os.close(deep_fd)
            deep_fd = child
            deep_path += b"/d"
        write_file_at(deep_fd, b"sentinel.bin")
        os.fchmod(deep_fd, 0o700)
        deep_identity = os.fstat(deep_fd)
        require(deep_path.count(b"/") > 64, "deep path must exceed 64 components")
        report = run_harness(binary, "run", deep_path)
        require(report.get("result") == "OK" and
                (report["device"], report["inode"]) ==
                (deep_identity.st_dev, deep_identity.st_ino),
                f"path with more than 64 components failed: {report}")
        os.close(deep_fd)

        long_fd = os.dup(root_fd)
        long_path = os.fsencode(fixtures)
        long_index = 0
        while len(long_path) <= 4300:
            name = (f"long-{long_index:02d}-" + "x" * 220).encode()
            child = directory_at(long_fd, name)
            os.close(long_fd)
            long_fd = child
            long_path += b"/" + name
            long_index += 1
        write_file_at(long_fd, b"sentinel.bin", PAYLOAD)
        os.fchmod(long_fd, 0o700)
        long_identity = os.fstat(long_fd)
        require(len(long_path) > 4096,
                f"real descriptor-created long path must exceed PATH_MAX: {len(long_path)}")
        names_before = sorted(os.listdir(long_fd))
        sentinel_before = os.stat(b"sentinel.bin", dir_fd=long_fd, follow_symlinks=False)
        report = run_harness(binary, "run", long_path, timeout=20)
        require(report.get("result") == "OK" and
                (report["device"], report["inode"]) ==
                (long_identity.st_dev, long_identity.st_ino),
                f"unbounded path >4096 bytes did not open its dirfd-created inode: {report}")
        sentinel_after = os.stat(b"sentinel.bin", dir_fd=long_fd, follow_symlinks=False)
        require(sorted(os.listdir(long_fd)) == names_before and
                (sentinel_after.st_dev, sentinel_after.st_ino, sentinel_after.st_mode,
                 sentinel_after.st_size, sentinel_after.st_mtime_ns) ==
                (sentinel_before.st_dev, sentinel_before.st_ino, sentinel_before.st_mode,
                 sentinel_before.st_size, sentinel_before.st_mtime_ns),
                "long-path opener changed or created output entries")
        os.close(long_fd)
    finally:
        os.close(root_fd)
    print("PASS: Unicode/spaces/colon/backslash/non-NUL controls, >64 components, and real >4096-byte dirfd path",
          flush=True)


def access_modes_types_and_owners(binary, fixtures, output):
    root_fd = os.open(fixtures, DIRECTORY_FLAGS)
    try:
        for mode in (0o700,):
            metadata = create_directory(root_fd, f"valid-{mode:o}", mode)
            path = Path(fixtures) / f"valid-{mode:o}"
            stable_expect(binary, path, "OK", metadata, tree=path)
        empty = create_directory(root_fd, "empty-output", with_payload=False)
        stable_expect(binary, Path(fixtures) / "empty-output", "OK", empty,
                      tree=Path(fixtures) / "empty-output")

        for mode in (0o750, 0o701, 0o1700, 0o2700, 0o4700, 0o7700):
            metadata = create_directory(root_fd, f"invalid-{mode:o}", mode)
            require(stat.S_IMODE(metadata.st_mode) == mode,
                    f"special permission fixture was not retained: {mode:o} {metadata.st_mode & 0o7777:o}")
            path = Path(fixtures) / f"invalid-{mode:o}"
            stable_expect(binary, path, "INVALID", tree=path)

        wrong_owner = Path(fixtures) / "wrong-owner-final"
        os.mkdir(wrong_owner, 0o700)
        sentinel = wrong_owner / "sentinel.bin"
        sentinel.write_bytes(PAYLOAD)
        os.chmod(wrong_owner, 0o777)
        sudo_fixture(output, "chown", wrong_owner, "0:0")
        sudo_fixture(output, "chmod", wrong_owner, "0777")
        metadata = wrong_owner.stat()
        require(metadata.st_uid == 0 and stat.S_IMODE(metadata.st_mode) == 0o777,
                "mandatory accessible real wrong-owner final fixture setup failed")
        stable_expect(binary, wrong_owner, "INVALID", tree=wrong_owner)

        search_only = Path(fixtures) / "root-owned-search-only"
        os.mkdir(search_only, 0o700)
        owned_output = search_only / "owned-output"
        os.mkdir(owned_output, 0o700)
        (owned_output / "sentinel.bin").write_bytes(PAYLOAD)
        os.chmod(owned_output, 0o700)
        sudo_fixture(output, "chown", search_only, "0:0")
        sudo_fixture(output, "chmod", search_only, "0111")
        ancestor = search_only.stat()
        final = owned_output.stat()
        require(ancestor.st_uid == 0 and stat.S_IMODE(ancestor.st_mode) == 0o111 and
                final.st_uid == os.geteuid() and stat.S_IMODE(final.st_mode) == 0o700,
                "mandatory root-owned 0111 ancestor or owned leaf fixture failed")
        stable_expect(binary, owned_output, "OK", final)

        non_directory = Path(fixtures) / "not-a-directory"
        non_directory.write_bytes(PAYLOAD)
        stable_expect(binary, non_directory, "IO")
        fifo = Path(fixtures) / "final-fifo"
        os.mkfifo(fifo, 0o600)
        stable_expect(binary, fifo, "IO")
        socket_path = Path(fixtures) / "final-socket"
        import socket
        listener = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
        try:
            # Keep sockaddr_un below its pathname bound even when the CI output
            # directory is long; the actual socket inode stays in this fixture.
            listener.bind(f"/proc/self/fd/{root_fd}/final-socket")
        finally:
            listener.close()
        stable_expect(binary, socket_path, "IO")

        target_fd = os.open(fixtures, DIRECTORY_FLAGS)
        try:
            target = directory_at(target_fd, b"symlink-target")
            write_file_at(target, b"sentinel.bin")
            os.fchmod(target, 0o700)
            os.close(target)
        finally:
            os.close(target_fd)
        target_path = Path(fixtures) / "symlink-target"
        for index in range(1, 4):
            parent_path = Path(fixtures) / f"symlink-parent-{index}"
            parent_path.mkdir(mode=0o700)
            os.chmod(parent_path, 0o700)
            link = parent_path / "link"
            link.symlink_to(target_path, target_is_directory=True)
            nested = parent_path / "before" / "middle"
            nested.mkdir(parents=True, mode=0o700)
            os.chmod(parent_path / "before", 0o700)
            os.chmod(nested, 0o700)
            if index == 1:
                candidate = parent_path / "link" / "owned-child"
                child = target_path / "owned-child"
                child.mkdir(mode=0o700)
                (child / "sentinel.bin").write_bytes(PAYLOAD)
                os.chmod(child, 0o700)
            elif index == 2:
                candidate = parent_path / "before" / "link"
                candidate.symlink_to(target_path, target_is_directory=True)
                candidate = candidate / "owned-child"
            else:
                candidate = parent_path / "before" / "middle" / "link"
                candidate.symlink_to(target_path, target_is_directory=True)
            report = run_harness(binary, "run", candidate)
            require(report.get("result") == "IO" and report["acquisitions"] == report["retirements"],
                    f"symlink at path component {index} was not rejected without leakage: {report}")
        final_link = Path(fixtures) / "final-link"
        final_link.symlink_to(target_path, target_is_directory=True)
        report = run_harness(binary, "run", final_link)
        require(report.get("result") == "IO" and report["acquisitions"] == report["retirements"],
                f"final symlink was not rejected: {report}")
    finally:
        os.close(root_fd)
    print("PASS: exact/nonmatching/special modes, wrong owner, search-only root ancestor, special files and symlinks",
          flush=True)


def sudo_fixture(output, command, path, value):
    path = Path(path)
    root = Path(output).resolve(strict=True)
    resolved = path.resolve(strict=True)
    require(command in ("chown", "chmod") and path.is_absolute() and
            resolved != root and resolved.is_relative_to(root) and
            ".." not in path.parts and not path.is_symlink(),
            "privileged fixture operation must stay below the explicit output directory")
    completed = subprocess.run(["sudo", "-n", command, "--", value, str(path)],
                               stdin=subprocess.DEVNULL, stdout=subprocess.PIPE,
                               stderr=subprocess.PIPE, timeout=10, check=False)
    require(completed.returncode == 0,
            f"mandatory hosted sudo {command} fixture failed: {completed.stderr[-2000:]!r}")


def replacement_cases(binary, fixtures):
    case_root = fixtures / "replacement-cases"
    case_root.mkdir(mode=0o700)
    outside = case_root / "outside"
    outside.mkdir(mode=0o700)
    os.chmod(outside, 0o700)
    (outside / "sentinel.bin").write_bytes(b"OUTSIDE REPLACEMENT MUST NOT BE OPENED")
    outside_before = tree_snapshot(outside)

    for selected in ("ancestor", "middle", "final"):
        case = case_root / selected
        case.mkdir(mode=0o700)
        os.chmod(case, 0o700)
        ancestor = case / "replace-ancestor"
        middle = ancestor / "replace-middle"
        output_path = middle / "replace-final"
        for directory in (ancestor, middle, output_path):
            directory.mkdir(mode=0o700)
            os.chmod(directory, 0o700)
        (output_path / "sentinel.bin").write_bytes(PAYLOAD)
        replace_path = {"ancestor": ancestor, "middle": middle, "final": output_path}[selected]
        replacement_original = replace_path.stat()
        final_original = output_path.stat()
        final_relative = output_path.relative_to(replace_path)
        before = tree_snapshot(case)
        report = run_harness(binary, "run", output_path,
                             ("--replace", os.fsencode(replace_path.name).hex(),
                              os.fsencode(replace_path).hex(), os.fsencode(outside).hex()))
        require(report.get("result") == "OK" and report["replacement_count"] == 1 and
                (report["device"], report["inode"]) ==
                (final_original.st_dev, final_original.st_ino) and
                (report["replacement_device"], report["replacement_inode"]) ==
                (replacement_original.st_dev, replacement_original.st_ino),
                f"replacement did not retain the held {selected} and original output: {report}")
        held = Path(str(replace_path) + ".held")
        held_output = held / final_relative
        require(held.is_dir() and (held_output / "sentinel.bin").read_bytes() == PAYLOAD and
                held_output.stat().st_ino == final_original.st_ino and
                stat.S_IMODE(held_output.stat().st_mode) == 0o700,
                f"original inode/content was not retained during {selected} replacement")
        require(tree_snapshot(outside) == outside_before,
                "opener entered or modified outside replacement sentinel")
        require(replace_path.is_symlink() and tree_snapshot(case) != before,
                "replacement hook did not change the pathname as intended")
    print("PASS: deterministic ancestor/intermediate/final replacement returns held inode only",
          flush=True)


def fault_sweeps(binary, fixtures):
    shallow = fixtures / "fault-success"
    shallow.mkdir(mode=0o700)
    os.chmod(shallow, 0o700)
    (shallow / "sentinel.bin").write_bytes(PAYLOAD)
    before = tree_snapshot(shallow)
    baseline = run_harness(binary, "run", shallow)
    require(baseline["result"] == "OK", f"fault baseline did not succeed: {baseline}")
    calls = baseline["calls"]
    measured = sum(calls[name] for name in ("open", "openat", "fstat", "close", "malloc"))
    report = run_harness(binary, "sweep", shallow, timeout=30)
    require(report["cleanup_failures"] > 0 and report["cleanup_failures"] % 2 == 0,
            f"paired cleanup error/EINTR cases absent: {report}")
    require(report == {"sweep": "OK", "kind": "success-path", "measured_operations": measured,
                       "failure_ordinals": measured,
                       "eintr_ordinals": measured - calls["malloc"],
                       "cleanup_failures": report["cleanup_failures"], "metadata_cases": 3,
                       "uid_recheck": True, "ledger": 0, "fd_count": 0,
                       "allocation_ledger": 0, "baseline_calls": calls},
            f"measured syscall/allocation failure, EINTR and cleanup sweeps differ: {report}")
    require(tree_snapshot(shallow) == before, "fault sweeps mutated existing output contents or modes")

    invalid = fixtures / "fault-invalid-mode"
    invalid.mkdir(mode=0o700)
    (invalid / "sentinel.bin").write_bytes(PAYLOAD)
    os.chmod(invalid, 0o750)
    require(stat.S_IMODE(invalid.stat().st_mode) == 0o750, "invalid cleanup mode setup")
    before_invalid = tree_snapshot(invalid)
    invalid_baseline = run_harness(binary, "run", invalid)
    require(invalid_baseline["result"] == "INVALID", "invalid mode baseline unexpectedly passed")
    closes = invalid_baseline["calls"]["close"]
    require(closes > 0, "invalid metadata path did not acquire any descriptor")
    invalid_report = run_harness(binary, "cleanup-sweep", invalid, timeout=30)
    require(invalid_report == {"sweep": "OK", "kind": "invalid-cleanup",
                               "measured_operations": closes, "failure_ordinals": closes,
                               "eintr_ordinals": closes, "cleanup_failures": 2 * closes,
                               "uid_recheck": False, "ledger": 0, "fd_count": 0,
                               "allocation_ledger": 0, "metadata_cases": 0,
                               "baseline_calls": invalid_baseline["calls"]},
            f"invalid-result cleanup close errors were not measured: {invalid_report}")
    require(tree_snapshot(invalid) == before_invalid,
            "invalid cleanup sweep mutated existing output contents or modes")
    print(f"PASS: {report['failure_ordinals']} failure ordinals, {report['eintr_ordinals']} EINTR, "
          f"{report['cleanup_failures'] + invalid_report['cleanup_failures']} cleanup faults, "
          "allocation/fd ledgers, real close-once semantics and effective-UID recheck", flush=True)


def repeated_lifetimes(binary, fixtures):
    path = fixtures / "repeated-lifetimes"
    path.mkdir(mode=0o700)
    os.chmod(path, 0o700)
    (path / "sentinel.bin").write_bytes(PAYLOAD)
    before = tree_snapshot(path)
    report = run_harness(binary, "repeat", path, timeout=30)
    require(report == {"repeat_check": "OK", "iterations": 64,
                       "retained_inode": True, "ledger": 0, "fd_count": 0,
                       "allocation_ledger": 0},
            f"64 repeated caller-owned descriptor lifetimes: {report}")
    require(tree_snapshot(path) == before, "repeated acquisition changed existing content/mode")


def main():
    if len(sys.argv) != 3:
        raise SystemExit("Usage: test_toolchain_output_dir.py HARNESS OUTPUT_DIR")
    require(sys.platform == "linux" and os.geteuid() != 0,
            "output-directory fixtures require a real non-root Linux runner")
    require(os.environ.get("GITHUB_ACTIONS") == "true" and
            os.environ.get("RUNNER_ENVIRONMENT") == "github-hosted",
            "output-directory tests run only on GitHub-hosted runners")
    binary = Path(sys.argv[1]).resolve(strict=True)
    output = Path(sys.argv[2]).resolve(strict=True)
    require(binary.is_file() and output.is_dir(), "explicit harness/output directory required")
    fixtures = output / f"output-dir-fixtures-{os.getpid()}"
    fixtures.mkdir(mode=0o700)
    os.chmod(fixtures, 0o700)

    lexical_cases(binary, fixtures)
    spelling_and_long_paths(binary, fixtures)
    access_modes_types_and_owners(binary, fixtures, output)
    replacement_cases(binary, fixtures)
    fault_sweeps(binary, fixtures)
    repeated_lifetimes(binary, fixtures)
    print("PASS: private silent output-directory API only; no driver, protocol, Android runtime, "
          "snapshot lease, preview or release acceptance", flush=True)


if __name__ == "__main__":
    main()
