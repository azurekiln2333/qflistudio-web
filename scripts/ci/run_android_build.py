#!/usr/bin/env python3
"""Run the Android Gradle build with bounded retries for Maven HTTP 429s."""

from __future__ import annotations

import argparse
import json
import re
import subprocess
import sys
import time
from pathlib import Path
from typing import Callable, TextIO


RETRY_DELAYS_SECONDS = (30, 90)
MAX_ATTEMPTS = len(RETRY_DELAYS_SECONDS) + 1
_TRUSTED_MAVEN_429 = re.compile(
    r"\bCould not[ \t]+(?:GET|HEAD)[ \t]+['\"]"
    r"https://(?:repo\.maven\.apache\.org/maven2|plugins\.gradle\.org/m2)/"
    r"[^'\"\s]+['\"]\.[ \t]+Received status code[ \t]+429[ \t]+from server:",
    re.IGNORECASE,
)


def is_retryable_maven_429(diagnostic: str) -> bool:
    """Match one same-line Gradle download diagnostic from a trusted host."""
    return bool(_TRUSTED_MAVEN_429.search(diagnostic))


def attempt_log_path(log_path: Path, attempt: int) -> Path:
    """Return a distinct sibling log path for one invocation attempt."""
    return log_path.with_name(f"{log_path.stem}.attempt-{attempt}{log_path.suffix}")


def _write_all(text: str, console: TextIO, attempt_log: TextIO, aggregate: TextIO) -> None:
    console.write(text)
    console.flush()
    attempt_log.write(text)
    attempt_log.flush()
    aggregate.write(text)
    aggregate.flush()


def run_build(
    command: list[str],
    log_path: Path,
    *,
    runner: Callable[..., object] | None = None,
    sleeper: Callable[[float], None] | None = None,
    console: TextIO | None = None,
) -> int:
    """Stream a command, retrying only explicit Maven 429 download failures."""
    if not command:
        raise ValueError("build command must not be empty")

    spawn = runner if runner is not None else subprocess.Popen
    sleep = sleeper if sleeper is not None else time.sleep
    output = console if console is not None else sys.stdout
    log_path.parent.mkdir(parents=True, exist_ok=True)
    for attempt in range(1, MAX_ATTEMPTS + 1):
        try:
            attempt_log_path(log_path, attempt).unlink()
        except FileNotFoundError:
            pass

    with log_path.open("w", encoding="utf-8", errors="replace", newline="") as aggregate:
        for attempt in range(1, MAX_ATTEMPTS + 1):
            current_log = attempt_log_path(log_path, attempt)
            retry_delay: int | None = None
            with current_log.open("w", encoding="utf-8", errors="replace", newline="") as attempt_stream:
                header = (
                    f"\n=== Android build attempt {attempt}/{MAX_ATTEMPTS} ===\n"
                    f"argv: {json.dumps(command, ensure_ascii=False)}\n"
                )
                _write_all(header, output, attempt_stream, aggregate)

                process = spawn(
                    command,
                    stdout=subprocess.PIPE,
                    stderr=subprocess.STDOUT,
                    text=True,
                    encoding="utf-8",
                    errors="replace",
                    bufsize=1,
                )
                stream = getattr(process, "stdout", None)
                if stream is None:
                    raise RuntimeError("build process did not provide a combined output stream")

                matched_this_attempt = False
                try:
                    for line in stream:
                        _write_all(line, output, attempt_stream, aggregate)
                        if is_retryable_maven_429(line):
                            matched_this_attempt = True
                    exit_code = process.wait()
                finally:
                    close_stream = getattr(stream, "close", None)
                    if callable(close_stream):
                        close_stream()
                footer = f"=== Android build attempt {attempt} exit code: {exit_code} ===\n"
                _write_all(footer, output, attempt_stream, aggregate)

                if exit_code == 0:
                    return 0
                if not matched_this_attempt or attempt == MAX_ATTEMPTS:
                    return exit_code

                retry_delay = RETRY_DELAYS_SECONDS[attempt - 1]
                notice = (
                    f"Retrying Android build after explicit Maven HTTP 429; "
                    f"attempt {attempt + 1}/{MAX_ATTEMPTS} in {retry_delay}s.\n"
                )
                _write_all(notice, output, attempt_stream, aggregate)

            assert retry_delay is not None
            sleep(retry_delay)

    raise AssertionError("unreachable")


def parse_invocation(argv: list[str]) -> tuple[Path, list[str]]:
    """Split wrapper options from the command without rewriting command argv."""
    try:
        separator = argv.index("--")
    except ValueError as error:
        raise ValueError("provide --log PATH followed by -- and the build command") from error

    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--log", required=True, type=Path)
    options = parser.parse_args(argv[:separator])
    command = argv[separator + 1 :]
    if not command:
        raise ValueError("build command after -- must not be empty")
    return options.log, command


def main(argv: list[str] | None = None) -> int:
    try:
        log_path, command = parse_invocation(sys.argv[1:] if argv is None else argv)
    except (ValueError, SystemExit) as error:
        if isinstance(error, SystemExit):
            return int(error.code or 0)
        print(f"android build retry wrapper: {error}", file=sys.stderr)
        return 2
    return run_build(command, log_path)


if __name__ == "__main__":
    raise SystemExit(main())
