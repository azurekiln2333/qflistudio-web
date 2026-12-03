#!/usr/bin/env python3
"""Hosted non-root fixtures for the real owned-request reader, never a driver."""

import json
import os
from pathlib import Path
import socket
import stat
import subprocess
import sys
import tempfile


MAX_BYTES = 65536


def require(condition, message):
    if not condition:
        raise AssertionError(message)


def invoke(binary, path, arguments=(), timeout=8):
    raw_path = path if isinstance(path, bytes) else os.fsencode(path)
    try:
        result = subprocess.run([str(binary), *arguments], input=raw_path,
                                stdout=subprocess.PIPE, stderr=subprocess.PIPE,
                                timeout=timeout, check=False)
    except subprocess.TimeoutExpired as error:
        raise AssertionError(f"reader/FIFO/fault check exceeded {timeout}s: {arguments!r}") from error
    require(result.returncode == 0,
            f"harness exit {result.returncode}: {result.stderr[-4000:]!r}")
    require(result.stderr == b"", f"unexpected harness diagnostics: {result.stderr[-4000:]!r}")
    try:
        return json.loads(result.stdout)
    except (UnicodeDecodeError, json.JSONDecodeError) as error:
        raise AssertionError(f"not one test JSON report: {result.stdout[-1000:]!r}") from error


def expect(binary, path, outcome, payload=None, arguments=(), event=False):
    report = invoke(binary, path, arguments)
    require(report.get("result") == outcome, f"expected {outcome}: {report}")
    require(report.get("outstanding") == 0 and report.get("fds") == 0,
            f"resource cleanup failed: {report}")
    if payload is None:
        require(report.get("length") == 0 and report.get("hexbytes") == "",
                f"failure exposed caller bytes: {report}")
    else:
        require(report.get("length") == len(payload) and
                report.get("hexbytes") == payload.hex(),
                f"safe raw bytes changed: {report}")
        require(report.get("leaf_opens") == 1, f"expected exactly one acquired leaf: {report}")
    if event:
        require(report.get("events", 0) > 0, f"injection scenario never ran: {report}")
    return report


def write_file(path, payload, mode=0o600):
    descriptor = os.open(path, os.O_WRONLY | os.O_CREAT | os.O_EXCL | os.O_CLOEXEC, 0o600)
    with os.fdopen(descriptor, "wb") as stream:
        stream.write(payload)
        # Finish buffered writes before setting special bits: a later write
        # clears setuid on the hosted non-root fixture.
        stream.flush()
        os.fchmod(stream.fileno(), mode)
    return path


def sudo_fixture(fixtures, command, path, value):
    """Only setup of this run's approved output tree can gain privilege."""
    target = Path(path)
    require(target.is_absolute() and target.is_relative_to(fixtures) and
            ".." not in target.parts and not target.is_symlink(),
            "privileged fixture operation escaped the approved output tree")
    completed = subprocess.run(["sudo", "-n", command, "--", value, str(target)],
                               stdin=subprocess.DEVNULL, stdout=subprocess.PIPE,
                               stderr=subprocess.PIPE, timeout=10, check=False)
    require(completed.returncode == 0,
            f"required hosted wrong-owner setup failed: {completed.stderr[-2000:]!r}")


def raw_paths_and_bytes(binary, fixtures):
    owned = fixtures / "owned requests"
    owned.mkdir(mode=0o700)
    payloads = [b"", b"not JSON", b"\x00\xff\x80\xc0\x80\xed\xa0\x80\r\n",
                bytes(range(256)) * 256, b"a" * (MAX_BYTES - 1)]
    names = ["empty", "plain bytes", "\u8bf7\u6c42 \U0001f600", "exact65536", "below65536"]
    for name, payload in zip(names, payloads):
        path = write_file(owned / name, payload)
        expect(binary, path, "OK", payload)
        require(path.read_bytes() == payload and stat.S_IMODE(path.stat().st_mode) == 0o600,
                "reader modified source bytes or mode")
    odd_name = os.fsencode(owned) + b'/literal\xff\x80 name %2e%2e : ? \\ "\t\n'
    write_file(odd_name, b"non-UTF8 path bytes\x00stay raw")
    expect(binary, odd_name, "OK", b"non-UTF8 path bytes\x00stay raw")
    oversized = write_file(owned / "above65536", bytes(range(256)) * 256 + b"x")
    report = expect(binary, oversized, "TOO_LARGE")
    require(report["read_calls"] == 0 and report["bytes_read"] == 0,
            "initial oversize was read before rejection")
    sparse = write_file(owned / "sparse above65536", b"")
    with sparse.open("r+b") as stream:
        stream.truncate(MAX_BYTES + 1)
    require(sparse.stat().st_size == MAX_BYTES + 1, "sparse fixture size")
    report = expect(binary, sparse, "TOO_LARGE")
    require(report["read_calls"] == 0, "sparse oversize was read")

    safe = write_file(owned / "self-check", bytes(range(128)) + b"owned\x00request\xff")
    original_payload = safe.read_bytes()
    original_mode = stat.S_IMODE(safe.stat().st_mode)
    api = invoke(binary, safe, ("--api-check",))
    require(api == {"api_check": "OK"}, f"argument/release contract: {api}")
    report = invoke(binary, safe, ("--self-check",), timeout=30)
    require(report.get("self_check") == "OK" and report.get("iterations") == 64 and
            report.get("outstanding") == 0 and report.get("fds") == 0 and
            report.get("failure_ordinals", 0) > 0 and report.get("eintr_ordinals", 0) > 0,
            f"measured syscall/allocation/EINTR sweep failed: {report}")
    require(safe.read_bytes() == original_payload and
            stat.S_IMODE(safe.stat().st_mode) == original_mode,
            "fault/repeated reader tests modified the real request")
    print(f"PASS: {report['failure_ordinals']} measured syscall/allocation failure ordinals, "
          f"{report['eintr_ordinals']} EINTR ordinals, short reads, 64 read/release cycles, no leaks",
          flush=True)
    raw = os.fsencode(safe)
    invalid_paths = [b"", b"/", b"relative/request", b"//request", raw + b"/", raw + b"\x00",
                     raw + b"\x00ignored", os.fsencode(owned) + b"//self-check",
                     os.fsencode(owned) + b"/./self-check",
                     os.fsencode(owned) + b"/../owned requests/self-check"]
    for invalid in invalid_paths:
        report = expect(binary, invalid, "INVALID")
        require(report["read_calls"] == 0 and report["leaf_opens"] == 0,
                "non-canonical path acquired a request")
    expect(binary, owned / "does not exist", "IO")
    expect(binary, owned / ("x" * 256), "IO")
    # Stable hard links are regular files; this slice invents no link-count=1 rule.
    linked = owned / "safe hard link"
    os.link(safe, linked)
    expect(binary, linked, "OK", safe.read_bytes())
    return safe


def access_and_types(binary, fixtures):
    payload = b"safe owner mode file\x00\xff"
    modes = fixtures / "mode cases"
    modes.mkdir(mode=0o700)
    for mode in (0o400, 0o644, 0o640, 0o660, 0o700, 0o1600, 0o2600, 0o4600):
        path = write_file(modes / f"mode-{mode:o}", payload, mode)
        require(stat.S_IMODE(path.stat().st_mode) == mode, f"setup lost mode {mode:o}")
        report = expect(binary, path, "INVALID")
        require(report["read_calls"] == 0, "unsafe mode was read")
    for mode in (0, 0o200):
        path = write_file(modes / f"unreadable-{mode:o}", payload, mode)
        report = expect(binary, path, "IO")
        require(report["read_calls"] == 0, "unreadable mode was read")
    directory = modes / "directory leaf"
    directory.mkdir(mode=0o700)
    expect(binary, directory, "INVALID")
    fifo = modes / "fifo leaf"
    os.mkfifo(fifo, 0o600)
    expect(binary, fifo, "INVALID")  # A blocking open is a hard subprocess timeout failure.
    endpoint = modes / "socket leaf"
    with socket.socket(socket.AF_UNIX, socket.SOCK_STREAM) as listener:
        # A full hosted output path exceeds sockaddr_un.sun_path. Bind this
        # fixture's relative name; the reader still receives an absolute path.
        previous_cwd = os.getcwd()
        try:
            os.chdir(modes)
            listener.bind("socket leaf")
        finally:
            os.chdir(previous_cwd)
        os.chmod(endpoint, 0o600)
        expect(binary, endpoint, "IO")

    real = modes / "real directory"
    real.mkdir(mode=0o700)
    leaf = write_file(real / "request", payload)
    symlink = modes / "symlink leaf"
    symlink.symlink_to(leaf)
    expect(binary, symlink, "IO")
    linked_parent = modes / "symlink parent"
    linked_parent.symlink_to(real, target_is_directory=True)
    expect(binary, linked_parent / "request", "IO")
    dangling = modes / "dangling symlink"
    dangling.symlink_to(modes / "missing")
    expect(binary, dangling, "IO")
    no_search = modes / "no search parent"
    no_search.mkdir(mode=0o700)
    write_file(no_search / "request", payload)
    os.chmod(no_search, 0)
    expect(binary, no_search / "request", "IO")
    os.chmod(no_search, 0o700)

    # Wrong-owner fixtures are real root-owned objects, setup via sudo only
    # below this hosted run's explicit output. The reader always runs non-root.
    wrong_parent = fixtures / "wrong owner parent"
    wrong_parent.mkdir(mode=0o755)
    write_file(wrong_parent / "request", payload)
    sudo_fixture(fixtures, "chown", wrong_parent, "0:0")
    require(wrong_parent.stat().st_uid == 0, "wrong-owner parent setup was not applied")
    report = expect(binary, wrong_parent / "request", "INVALID")
    require(report["leaf_opens"] == 0 and report["read_calls"] == 0,
            "wrong-owner containing directory was not rejected before leaf acquisition")
    for mode, outcome in ((0o644, "INVALID"), (0o600, "IO")):
        wrong_file = write_file(modes / f"root-owned-file-{mode:o}", payload, mode)
        sudo_fixture(fixtures, "chown", wrong_file, "0:0")
        require(wrong_file.stat().st_uid == 0, "wrong-owner leaf setup was not applied")
        report = expect(binary, wrong_file, outcome)
        require(report["read_calls"] == 0, "wrong-owner file bytes were read")

    # A system ancestor need only be searchable, not readable or caller-owned.
    search = fixtures / "root owned search only"
    search.mkdir(mode=0o700)
    parent = search / "actual owner containing directory"
    parent.mkdir(mode=0o700)
    leaf = write_file(parent / "spaces \u4e2d\u6587 request", payload)
    sudo_fixture(fixtures, "chown", search, "0:0")
    sudo_fixture(fixtures, "chmod", search, "0111")
    require(search.stat().st_uid == 0 and stat.S_IMODE(search.stat().st_mode) == 0o111,
            "root search-only ancestor setup failed")
    expect(binary, leaf, "OK", payload)
    os.chmod(parent, 0o111)
    expect(binary, leaf, "OK", payload)
    os.chmod(parent, 0o700)
    print("PASS: mandatory non-root wrong-parent/file-owner fixtures and root-owned "
          "0111 ancestor; unsafe modes, links, FIFO/socket, search-only containing directory",
          flush=True)


def mutations_and_metadata(binary, fixtures, safe):
    payload = safe.read_bytes()
    for field in ("uid", "gid", "mode", "inode", "device", "size", "links", "mtime", "ctime"):
        expect(binary, safe, "INVALID", arguments=("--change", f"file-{field}"), event=True)
    for field in ("uid", "gid", "mode", "inode", "device"):
        expect(binary, safe, "INVALID", arguments=("--change", f"parent-{field}"), event=True)
    expect(binary, safe, "OK", payload, arguments=("--change", "file-atime"), event=True)
    expect(binary, safe, "INVALID", arguments=("--uid-change",), event=True)
    report = expect(binary, safe, "INVALID", arguments=("--initial-owner",), event=True)
    require(report["read_calls"] == 0, "wrong descriptor owner was checked after reading")
    expect(binary, safe, "INVALID", arguments=("--early-eof",), event=True)

    changing = fixtures / "deterministic changes"
    changing.mkdir(mode=0o700)
    for operation in ("append", "truncate", "overwrite", "chmod"):
        source = write_file(changing / operation, payload)
        expect(binary, source, "INVALID", arguments=("--mutate", operation), event=True)
    streamed = write_file(changing / "streamed over limit", b"x" * (MAX_BYTES + 1))
    report = expect(binary, streamed, "TOO_LARGE", arguments=("--stream-growth",), event=True)
    require(report["bytes_read"] == MAX_BYTES + 1, "stream cap did not probe the extra byte")

    outside = changing / "replacement target"
    outside.mkdir(mode=0o700)
    outside_payload = b"MUST NOT READ REPLACEMENT OR OUTSIDE INODE"
    outside_file = write_file(outside / "request", outside_payload)
    for operation in ("replace-leaf", "replace-parent"):
        original_parent = changing / f"original-{operation}"
        original_parent.mkdir(mode=0o700)
        original = write_file(original_parent / "request", payload)
        target = outside_file if operation == "replace-leaf" else outside
        report = invoke(binary, original, (f"--{operation}", str(target)))
        require(report.get("events") == 1 and report.get("result") in ("OK", "INVALID", "IO") and
                report.get("outstanding") == 0 and report.get("fds") == 0,
                f"replacement scenario failed or leaked: {report}")
        if report["result"] == "OK":
            require(report["hexbytes"] == payload.hex() and report["length"] == len(payload),
                    "reader consumed a replacement/outside inode")
        else:
            require(report["hexbytes"] == "" and report["length"] == 0,
                    "failed pathname replacement exposed bytes")
        require(report["leaf_opens"] == 1, "reader reopened a checked pathname")
    print("PASS: descriptor-bound before/after metadata, real append/truncate/overwrite/chmod, "
          "short EOF, streamed cap and post-acquisition leaf/parent replacement", flush=True)


def main():
    if len(sys.argv) != 3:
        raise SystemExit("Usage: test_toolchain_request_files.py HARNESS OUTPUT_DIR")
    require(sys.platform == "linux" and os.geteuid() != 0,
            "owned-request fixture gate requires the real non-root hosted Linux user")
    binary = Path(sys.argv[1]).resolve(strict=True)
    output = Path(sys.argv[2]).resolve(strict=True)
    require(binary.is_file() and output.is_dir(), "explicit harness/output directory required")
    fixtures = Path(tempfile.mkdtemp(prefix="owned-request-fixtures-", dir=output))
    os.chmod(fixtures, 0o700)
    safe = raw_paths_and_bytes(binary, fixtures)
    access_and_types(binary, fixtures)
    mutations_and_metadata(binary, fixtures, safe)
    print("PASS: actual owned-request raw reader/release only; no JSON, project, lease, "
          "Android UID, driver, receiver or preview acceptance")


if __name__ == "__main__":
    main()
