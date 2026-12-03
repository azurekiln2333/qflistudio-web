#!/usr/bin/env python3
"""Mandatory real non-root hosted project-open fixtures, not a driver gate."""

import fcntl
import hashlib
import json
import os
from pathlib import Path
import socket
import stat
import subprocess
import sys
import tempfile


ROOT_LIMIT = 4096
ENTRY_LIMIT = 240
MAX_COMPONENTS = 64
PAYLOAD = b"ORIGINAL project inode\x00\xff\x80\r\n" + bytes(range(256))


def require(condition, message):
    if not condition:
        raise AssertionError(message)


def invoke(binary, api, raw, root=None, arguments=(), timeout=10):
    command = [str(binary), api]
    if root is not None:
        command.append(os.fsdecode(root))
    command.extend(os.fsdecode(value) for value in arguments)
    data = raw if isinstance(raw, bytes) else os.fsencode(raw)
    try:
        completed = subprocess.run(command, input=data, stdout=subprocess.PIPE,
                                   stderr=subprocess.PIPE, timeout=timeout, check=False)
    except subprocess.TimeoutExpired as error:
        raise AssertionError(f"project/FIFO/fault check exceeded {timeout}s: {api}, {arguments!r}") from error
    require(completed.returncode == 0,
            f"harness exit {completed.returncode}: {completed.stderr[-5000:]!r}")
    require(not completed.stderr, f"unexpected harness diagnostics: {completed.stderr[-5000:]!r}")
    try:
        report = json.loads(completed.stdout)
    except (UnicodeDecodeError, json.JSONDecodeError) as error:
        raise AssertionError(f"not one test JSON report: {completed.stdout[-2000:]!r}") from error
    require(report.get("outstanding") == 0 and report.get("fds") == 0,
            f"ledger/actual descriptor cleanup failed: {report}")
    if api != "api-check":
        require(report.get("borrowed_retained") is True, f"borrowed fd was not preserved: {report}")
    return report


def expect(binary, api, raw, outcome, root=None, payload=None, identity=None,
           arguments=(), event=False, lexical=False):
    report = invoke(binary, api, raw, root, arguments)
    require(report.get("result") == outcome, f"expected {outcome}, got {report}")
    require(report.get("published") == (outcome == "OK"), f"output fd contract: {report}")
    if outcome == "OK":
        require(identity is not None, "successful fixture must have an independently observed inode")
        require((report["device"], report["inode"], report["uid"], report["mode"], report["size"]) ==
                (identity.st_dev, identity.st_ino, identity.st_uid, identity.st_mode, identity.st_size),
                f"returned descriptor is not the original actual inode/type/owner: {report}")
        require(report["uid"] == os.geteuid() and report["flags"] & os.O_ACCMODE == os.O_RDONLY and
                not report["flags"] & os.O_PATH and report["fd_flags"] & fcntl.FD_CLOEXEC,
                f"readable/CLOEXEC output flags: {report}")
        if api == "entry":
            require(payload is not None and stat.S_ISREG(report["mode"]) and
                    report["flags"] & os.O_NONBLOCK and report["leaf_opens"] == 1,
                    f"entry regular/read-only/nonblocking/open-once contract: {report}")
            require(report["length"] == len(payload) and report["hexbytes"] == payload.hex(),
                    "returned descriptor did not retain exact original sentinel bytes")
        else:
            require(stat.S_ISDIR(report["mode"]) and report["length"] == 0 and report["hexbytes"] == "",
                    f"root is not a directory or library reporter exposed bytes: {report}")
        require(report["acquisitions"] == report["retirements"] + 1, "successful fd ownership transfer")
    else:
        require(report["length"] == 0 and report["hexbytes"] == "" and
                report["acquisitions"] == report["retirements"],
                f"failure exposed bytes or retained acquired descriptors: {report}")
    if api == "entry":
        require(report["calls"]["open"] == 0, "entry reopened the root pathname")
    if event:
        require(report["events"] == 1, f"deterministic hook did not run exactly once: {report}")
    if lexical:
        require(all(count == 0 for count in report["calls"].values()) and
                report["acquisitions"] == 0, f"invalid spelling reached filesystem operations: {report}")
    return report


def write_file(path, payload=PAYLOAD, mode=0o600, directory_fd=None):
    fd = os.open(path, os.O_WRONLY | os.O_CREAT | os.O_EXCL | os.O_CLOEXEC,
                 0o600, dir_fd=directory_fd)
    with os.fdopen(fd, "wb") as stream:
        stream.write(payload)
        stream.flush()  # Set special bits only after all writes have completed.
        os.fchmod(stream.fileno(), mode)
    return os.stat(path, dir_fd=directory_fd, follow_symlinks=False)


def directory(path, mode=0o700):
    path.mkdir(mode=0o700)
    os.chmod(path, mode)
    return path


def make_entry(root, raw, payload=PAYLOAD, mode=0o600):
    parts = raw.split(b"/") if isinstance(raw, bytes) else os.fsencode(raw).split(b"/")
    fd = os.open(root, os.O_RDONLY | os.O_DIRECTORY | os.O_CLOEXEC | os.O_NOFOLLOW)
    try:
        for part in parts[:-1]:
            try:
                os.mkdir(part, 0o700, dir_fd=fd)
            except FileExistsError:
                pass
            next_fd = os.open(part, os.O_RDONLY | os.O_DIRECTORY | os.O_CLOEXEC | os.O_NOFOLLOW,
                              dir_fd=fd)
            os.close(fd)
            fd = next_fd
        return write_file(parts[-1], payload, mode, fd)
    finally:
        os.close(fd)


def fingerprint(root):
    """No atime comparison: caller's reporting reads may update access times."""
    result = {}

    def visit(path, relative):
        metadata = os.lstat(path)
        item = [metadata.st_dev, metadata.st_ino, metadata.st_mode,
                metadata.st_uid, metadata.st_gid, metadata.st_nlink,
                metadata.st_size, metadata.st_mtime_ns, metadata.st_ctime_ns]
        if stat.S_ISREG(metadata.st_mode):
            with open(path, "rb") as source:
                item.append(hashlib.sha256(source.read()).hexdigest())
        elif stat.S_ISLNK(metadata.st_mode):
            item.append(os.readlink(path))
        result[relative] = tuple(item)
        if stat.S_ISDIR(metadata.st_mode):
            for name in sorted(os.listdir(path)):
                visit(os.path.join(path, name), relative + b"/" + name)

    visit(os.fsencode(root), b".")
    return result


def stable_call(root, action):
    before = fingerprint(root)
    result = action()
    require(fingerprint(root) == before, "opener changed source bytes/modes/metadata or created output")
    return result


def sudo_fixture(fixtures, command, target, value):
    """Privilege is bounded to one non-symlink path inside this explicit run tree."""
    path = Path(target)
    require(command in ("chown", "chmod") and path.is_absolute() and
            path != fixtures and path.is_relative_to(fixtures) and
            ".." not in path.parts and not path.is_symlink() and
            path.resolve(strict=True).is_relative_to(fixtures),
            "privileged fixture operation escaped the explicit output subtree")
    completed = subprocess.run(["sudo", "-n", command, "--", value, str(path)],
                               stdin=subprocess.DEVNULL, stdout=subprocess.PIPE,
                               stderr=subprocess.PIPE, timeout=10, check=False)
    require(completed.returncode == 0,
            f"mandatory hosted sudo fixture failed: {completed.stderr[-2000:]!r}")


def spelling_and_limits(binary, fixtures):
    root = directory(fixtures / "owned project spaces \u4e2d\u6587 \U0001f600")
    controls = [b"index.html", b".hidden", b"...", b".dir/.entry", b"a b/\xe4\xb8\xad \xf0\x9f\x98\x80",
                b"percent%2e%2e%2f.html", b"fullwidth\xef\xbc\x9a.html", b"caseA", b"casea",
                "\u00e9.html".encode(), "e\u0301.html".encode()]
    for index, raw in enumerate(controls):
        payload = PAYLOAD + f" spelling {index}".encode()
        metadata = make_entry(root, raw, payload)
        stable_call(root, lambda: expect(binary, "entry", raw, "OK", root,
                                         payload=payload, identity=metadata))
    expect(binary, "root", root, "OK", identity=root.stat())
    # Root components preserve colon/backslash and non-NUL controls. These
    # controls are not accepted as entry names and are not normalized away.
    unusual = directory(root / "root:\\ literal\t\n\x01\x7f")
    expect(binary, "root", unusual, "OK", identity=unusual.stat())
    long_root = directory(root / ("long root " + "r" * 230))
    require(len(os.fsencode(long_root)) > ENTRY_LIMIT, "root positive control was too short")
    expect(binary, "root", long_root, "OK", identity=long_root.stat())

    root_bytes = os.fsencode(root)
    invalid_roots = [b"", b"relative", b"C:/root", b"//", b"//tmp", b"/./tmp", b"/../tmp",
                     root_bytes + b"/", root_bytes + b"//child", root_bytes + b"/./child",
                     root_bytes + b"/../child", root_bytes + b"\x00", root_bytes + b"\x00ignored"]
    for raw in invalid_roots:
        expect(binary, "root", raw, "INVALID", lexical=True)
    # '/' is canonical; ownership is a real metadata decision, not lexical failure.
    report = expect(binary, "root", b"/", "INVALID")
    require(report["acquisitions"] == 1 and report["calls"]["fstat"] > 0,
            "canonical slash did not undergo descriptor ownership/type checks")
    expect(binary, "root", b"/" + b"x" * ROOT_LIMIT, "TOO_LARGE", lexical=True)

    forbidden = [b"", b"/index.html", b"//index.html", b"C:index.html", b"c:/file",
                 b"C:\\file", b"file:stream", b"\\server\\file", b"a\\b", b".", b"..",
                 b"a/.", b"a/..", b"./index.html", b"../index.html", b"a//b", b"a/",
                 b"\x00", b"index.html\x00", b"index.html\x00ignored"]
    forbidden.extend(b"bad" + bytes([byte]) + b"name" for byte in (*range(1, 32), 127))
    for raw in forbidden:
        expect(binary, "entry", raw, "INVALID", root, lexical=True)
    for name in (b"a" * ENTRY_LIMIT, ("\u754c" * 80).encode()):
        require(len(name) == ENTRY_LIMIT, "entry byte-boundary fixture")
        metadata = make_entry(root, name)
        expect(binary, "entry", name, "OK", root, PAYLOAD, metadata)
        expect(binary, "entry", name + b"a", "TOO_LARGE", root, lexical=True)
    # 241 UTF-8 bytes, far fewer than 240 Unicode characters.
    multibyte_241 = ("\u754c" * 79 + "\U0001f600").encode()
    require(len(multibyte_241) == ENTRY_LIMIT + 1, "multibyte 241-byte fixture")
    expect(binary, "entry", multibyte_241, "TOO_LARGE", root, lexical=True)
    entry64 = b"/".join([b"d"] * (MAX_COMPONENTS - 1) + [b"f"])
    metadata = make_entry(root, entry64)
    expect(binary, "entry", entry64, "OK", root, PAYLOAD, metadata)
    entry65 = b"/".join([b"d"] * MAX_COMPONENTS + [b"f"])
    require(len(entry65) <= ENTRY_LIMIT, "component rejection must not hit byte ceiling first")
    make_entry(root, entry65)
    expect(binary, "entry", entry65, "INVALID", root, lexical=True)
    expect(binary, "entry", b"missing", "IO", root)
    expect(binary, "root", root / "missing", "IO")
    expect(binary, "root", root / ("x" * 256), "IO")
    expect(binary, "root", root / "index.html", "IO")

    # Create a real >PATH_MAX spelling through dirfds, never one whole-path
    # mkdir/open. Exactly 4096 bytes must work; existing 4097 is TOO_LARGE.
    base = directory(fixtures / "root length and count")
    fd = os.open(base, os.O_RDONLY | os.O_DIRECTORY | os.O_CLOEXEC | os.O_NOFOLLOW)
    raw = os.fsencode(base)
    components = 0
    try:
        for _ in range(70):
            name = b"d"
            os.mkdir(name, 0o700, dir_fd=fd)
            next_fd = os.open(name, os.O_RDONLY | os.O_DIRECTORY | os.O_CLOEXEC | os.O_NOFOLLOW,
                              dir_fd=fd)
            os.close(fd)
            fd = next_fd
            raw += b"/" + name
            components += 1
        require(components > MAX_COMPONENTS, "root component-count positive control")
        expect(binary, "root", raw, "OK", identity=os.fstat(fd))
        while len(raw) < ROOT_LIMIT:
            remaining = ROOT_LIMIT - len(raw)
            width = min(200, remaining - 1)
            if remaining - width - 1 == 1:
                width -= 1
            require(width > 0, "cannot construct exact long root spelling")
            name = b"r" * width
            os.mkdir(name, 0o700, dir_fd=fd)
            next_fd = os.open(name, os.O_RDONLY | os.O_DIRECTORY | os.O_CLOEXEC | os.O_NOFOLLOW,
                              dir_fd=fd)
            os.close(fd)
            fd = next_fd
            raw += b"/" + name
        require(len(raw) == ROOT_LIMIT, "root did not reach exactly 4096 bytes")
        write_file(b"entry", PAYLOAD, directory_fd=fd)
        identity = os.fstat(fd)
        leaf_before = os.stat(b"entry", dir_fd=fd, follow_symlinks=False)
        names_before = sorted(os.listdir(fd))
        expect(binary, "root", raw, "OK", identity=identity)
        require(sorted(os.listdir(fd)) == names_before and
                os.stat(b"entry", dir_fd=fd, follow_symlinks=False) == leaf_before,
                "4096-byte root open created output or changed its entry metadata")
        parent_fd = os.open(b"..", os.O_RDONLY | os.O_DIRECTORY | os.O_CLOEXEC,
                            dir_fd=fd)
        try:
            last = raw.rsplit(b"/", 1)[1]
            os.rename(last, last + b"x", src_dir_fd=parent_fd, dst_dir_fd=parent_fd)
            raw4097 = raw + b"x"
            require(len(raw4097) == ROOT_LIMIT + 1 and
                    os.stat(last + b"x", dir_fd=parent_fd).st_ino == identity.st_ino,
                    "4097-byte root must be an actual existing inode")
            expect(binary, "root", raw4097, "TOO_LARGE", lexical=True)
        finally:
            os.close(parent_fd)
    finally:
        os.close(fd)
    print("PASS: root 4096/4097 bytes and >64 components; entry 240/241 UTF-8 bytes, "
          "64/65 components; canonical grammar, controls, spaces/Unicode and no normalization", flush=True)
    return root


def access_owners_and_types(binary, fixtures):
    root = directory(fixtures / "access and types", 0o755)
    for mode in (0o400, 0o444, 0o600, 0o640, 0o644, 0o755, 0o1600, 0o2600, 0o4600):
        name = f"readable-{mode:o}".encode()
        metadata = make_entry(root, name, mode=mode)
        require(stat.S_IMODE(metadata.st_mode) == mode, f"file mode fixture {mode:o}")
        expect(binary, "entry", name, "OK", root, PAYLOAD, metadata)
    for mode in (0, 0o200):
        name = f"unreadable-{mode:o}".encode()
        make_entry(root, name, mode=mode)
        expect(binary, "entry", name, "IO", root)
    empty = make_entry(root, b"empty", b"")
    expect(binary, "entry", b"empty", "OK", root, b"", empty)
    large = bytes(range(256)) * 257 + b"above 64KiB project entry\x00\xff"
    require(len(large) > 65536, "large positive project-file control")
    metadata = make_entry(root, b"larger than request file ceiling", large)
    expect(binary, "entry", b"larger than request file ceiling", "OK", root, large, metadata)
    source = root / "hardlink original"
    write_file(source)
    linked = root / "hardlink alias"
    os.link(source, linked)
    require(linked.stat().st_nlink == 2, "hard-link fixture")
    expect(binary, "entry", b"hardlink alias", "OK", root, PAYLOAD, linked.stat())

    for mode in (0o500, 0o555, 0o700, 0o750, 0o755, 0o1755, 0o2755):
        candidate = directory(root / f"readable-root-{mode:o}", mode)
        require(stat.S_IMODE(candidate.stat().st_mode) == mode, "root mode fixture")
        expect(binary, "root", candidate, "OK", identity=candidate.stat())
    for mode in (0, 0o111, 0o300):
        candidate = directory(root / f"unreadable-root-{mode:o}", mode)
        try:
            expect(binary, "root", candidate, "IO")
        finally:
            os.chmod(candidate, 0o700)

    nested = directory(root / "real nested")
    write_file(nested / "entry")
    expect(binary, "entry", b"real nested", "INVALID", root)
    fifo = root / "fifo"
    os.mkfifo(fifo, 0o600)
    expect(binary, "entry", b"fifo", "INVALID", root)  # No writer: blocking open must time out.
    expect(binary, "root", fifo, "IO")
    endpoint = root / "socket"
    with socket.socket(socket.AF_UNIX, socket.SOCK_STREAM) as listener:
        previous = os.getcwd()
        try:
            os.chdir(root)
            listener.bind("socket")
        finally:
            os.chdir(previous)
        expect(binary, "entry", b"socket", "IO", root)
    require(endpoint.is_socket(), "real socket fixture was not created")
    # Reusing a regular file as a path parent must not escape its type check.
    expect(binary, "entry", b"hardlink original/entry", "IO", root)
    expect(binary, "root", source / "entry", "IO")
    for name, target in (("inside link", source), ("dangling link", root / "missing"),
                         ("directory link", nested)):
        (root / name).symlink_to(target, target_is_directory=target == nested)
        expect(binary, "entry", os.fsencode(name), "IO", root)
        expect(binary, "root", root / name, "IO")
    expect(binary, "entry", b"directory link/entry", "IO", root)
    expect(binary, "root", root / "directory link" / "child", "IO")
    no_search = directory(root / "no search")
    write_file(no_search / "entry")
    os.chmod(no_search, 0)
    try:
        expect(binary, "entry", b"no search/entry", "IO", root)
        expect(binary, "root", no_search / "child", "IO")
    finally:
        os.chmod(no_search, 0o700)

    wrong_root = directory(fixtures / "root-owned project", 0o755)
    write_file(wrong_root / "entry", mode=0o644)
    sudo_fixture(fixtures, "chown", wrong_root, "0:0")
    require(wrong_root.stat().st_uid == 0, "real root-owned project fixture")
    expect(binary, "root", wrong_root, "INVALID")
    report = expect(binary, "entry", b"entry", "INVALID", wrong_root)
    require(report["calls"]["openat"] == 0, "wrong-owner borrowed root reached traversal")
    for mode, expected in ((0o644, "INVALID"), (0o600, "IO")):
        name = f"wrong-owner-{mode:o}"
        path = root / name
        write_file(path, mode=mode)
        sudo_fixture(fixtures, "chown", path, "0:0")
        require(path.stat().st_uid == 0, "real wrong-owner entry fixture")
        expect(binary, "entry", name.encode(), expected, root)

    search = directory(fixtures / "root-owned search-only ancestor")
    owned = directory(search / "readable owned project", 0o755)
    write_file(owned / "entry", mode=0o644)
    sudo_fixture(fixtures, "chown", search, "0:0")
    sudo_fixture(fixtures, "chmod", search, "0111")
    require(search.stat().st_uid == 0 and stat.S_IMODE(search.stat().st_mode) == 0o111,
            "mandatory real root-owned 0111 ancestor setup")
    expect(binary, "root", owned, "OK", identity=owned.stat())
    expect(binary, "entry", b"entry", "OK", owned, PAYLOAD, (owned / "entry").stat())
    # Intermediate entry directories need only be searchable, not readable or
    # caller-owned. No outputDir 0700 or request-file 0600 rule applies here.
    intermediate = directory(root / "root-owned searchable intermediate")
    leaf = intermediate / "entry"
    write_file(leaf)
    sudo_fixture(fixtures, "chown", intermediate, "0:0")
    sudo_fixture(fixtures, "chmod", intermediate, "0111")
    expect(binary, "entry", b"root-owned searchable intermediate/entry", "OK",
           root, PAYLOAD, leaf.stat())
    print("PASS: mandatory real non-root/sudo owner fixtures and root-owned 0111 walks; "
          "readability/modes, hard links, >64KiB/empty files, symlinks/FIFO/socket/nonregular types", flush=True)
    return root, source, fifo


def descriptors_faults_and_lifetimes(binary, fixtures, root, source, fifo):
    for kind, target, expected in (("opath", root, "INVALID"),
                                   ("file-ro", source, "INVALID"),
                                   ("file-wo", source, "INVALID"),
                                   ("file-rw", source, "INVALID"),
                                   ("fifo", fifo, "INVALID"),
                                   ("negative", root, "INVALID"),
                                   ("closed", root, "IO")):
        expect(binary, "entry", b"entry", expected, target, arguments=("--borrow", kind))
    normal = directory(fixtures / "faults and independent lifetimes")
    entry = b"one/two/three/entry"
    make_entry(normal, entry)
    for api, raw, borrowed, changes in (
            ("root", normal, None, ("root-owner", "root-type", "walk-type")),
            ("entry", entry, normal, ("root-owner", "root-type", "walk-type", "file-owner", "file-type"))):
        for change in changes:
            expect(binary, api, raw, "INVALID", borrowed,
                   arguments=("--metadata", change), event=True)
        expect(binary, api, raw, "INVALID", borrowed, arguments=("--uid-change",), event=True)
    for flags in ("write-only", "read-write"):
        report = expect(binary, "entry", entry, "INVALID", normal,
                        arguments=("--flags", flags), event=True)
        require(report["calls"]["openat"] == 0, "non-readonly borrowed access reached traversal")
    api = stable_call(normal, lambda: invoke(binary, "api-check", entry, normal))
    require(api == {"api_check": "OK", "outstanding": 0, "fds": 0}, f"API/null contract: {api}")
    report = stable_call(normal, lambda: invoke(binary, "self-check", entry, normal, timeout=75))
    require(report.get("self_check") == "OK" and report.get("iterations") == 64 and
            report.get("failure_ordinals", 0) > 0 and report.get("eintr_ordinals", 0) > 0 and
            report.get("cleanup_ordinals", 0) > 0, f"measured syscall/cleanup/EINTR gate: {report}")
    require(report["measured"]["root"]["open"] > 0 and
            report["measured"]["entry"]["open"] == 0 and
            report["measured"]["entry"]["fcntl"] > 0,
            "fault sweeps did not measure actual acquisition/borrowed-root operations")
    print(f"PASS: {report['failure_ordinals']} measured failure ordinals, "
          f"{report['eintr_ordinals']} EINTR ordinals, {report['cleanup_ordinals']} paired/invalid "
          "cleanup failures; close-once, actual process fd counts and 64 retained-fd lifetimes", flush=True)


def replacements(binary, fixtures):
    cases = directory(fixtures / "deterministic pathname replacements")
    outside = directory(cases / "outside")
    outside_payload = b"MUST NOT READ OUTSIDE REPLACEMENT SENTINEL\x00\xfe"
    outside_file = outside / "entry"
    write_file(outside_file, outside_payload)
    outside_before = fingerprint(outside)
    for scenario in ("root-ancestor", "root-final", "borrowed-root", "entry-parent", "entry-leaf"):
        case = directory(cases / scenario)
        project = directory(case / "project")
        parent = directory(project / "parent")
        safe = parent / "entry"
        write_file(safe)
        write_file(project / "entry")
        safe_before = safe.stat()
        if scenario == "root-ancestor":
            api, raw, borrowed = "root", project, None
            source, target, expected = case, outside, project.stat()
        elif scenario == "root-final":
            api, raw, borrowed = "root", project, None
            source, target, expected = project, outside, project.stat()
        elif scenario == "borrowed-root":
            api, raw, borrowed = "entry", b"parent/entry", project
            source, target, expected = project, outside, safe_before
        elif scenario == "entry-parent":
            api, raw, borrowed = "entry", b"parent/entry", project
            source, target, expected = parent, outside, safe_before
        else:
            api, raw, borrowed = "entry", b"parent/entry", project
            source, target, expected = safe, outside_file, safe_before
        report = invoke(binary, api, raw, borrowed,
                        arguments=("--replace", source, target))
        require(report["events"] == 1 and report["result"] in ("OK", "INVALID", "IO"),
                f"replacement hook did not run safely: {report}")
        if report["result"] == "OK":
            require((report["device"], report["inode"]) == (expected.st_dev, expected.st_ino),
                    "replacement returned another inode rather than the original held object")
            if api == "entry":
                require(report["hexbytes"] == PAYLOAD.hex() and report["length"] == len(PAYLOAD),
                        "replacement/outside sentinel was read")
        else:
            require(not report["published"] and report["hexbytes"] == "", "replacement failure leaked output")
        held = Path(str(source) + ".held")
        require(source.is_symlink() and held.exists(), "test replacement did not preserve original source")
        relocated_file = held / "project" / "parent" / "entry" if scenario == "root-ancestor" else (
            held / "parent" / "entry" if scenario in ("root-final", "borrowed-root") else (
                held / "entry" if scenario == "entry-parent" else held))
        require(relocated_file.read_bytes() == PAYLOAD and
                stat.S_IMODE(relocated_file.stat().st_mode) == 0o600,
                "opener changed original bytes or permissions during replacement")
        require(fingerprint(outside) == outside_before, "opener touched outside sentinel bytes or metadata")
    print("PASS: deterministic ancestor/final-root, borrowed-root, entry-parent/leaf replacement; "
          "original inode or failure only, outside sentinel unchanged, borrowed fd retained", flush=True)


def main():
    if len(sys.argv) != 3:
        raise SystemExit("Usage: test_toolchain_project_files.py HARNESS OUTPUT_DIR")
    require(sys.platform == "linux" and os.geteuid() != 0,
            "project fixtures require the actual non-root hosted Linux user")
    binary = Path(sys.argv[1]).resolve(strict=True)
    output = Path(sys.argv[2]).resolve(strict=True)
    require(binary.is_file() and output.is_dir(), "explicit harness/output directory required")
    fixtures = Path(tempfile.mkdtemp(prefix="project-files-fixtures-", dir=output))
    os.chmod(fixtures, 0o700)
    spelling_and_limits(binary, fixtures)
    root, source, fifo = access_owners_and_types(binary, fixtures)
    descriptors_faults_and_lifetimes(binary, fixtures, root, source, fifo)
    replacements(binary, fixtures)
    print("PASS: private project-root/entry API only; no composed driver/event ordering, snapshot lease, "
          "Android UID/SELinux/fdsan, receiver or preview acceptance", flush=True)


if __name__ == "__main__":
    main()
