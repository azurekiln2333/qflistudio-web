"""Hosted-source tests for the Android build retry wrapper."""

from __future__ import annotations

import io
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path
from typing import Iterable

from run_android_build import (
    MAX_ATTEMPTS,
    RETRY_DELAYS_SECONDS,
    attempt_log_path,
    is_retryable_maven_429,
    parse_invocation,
    run_build,
)


class FakeStream:
    def __init__(self, lines: Iterable[str]) -> None:
        self._lines = iter(lines)
        self.closed = False

    def __iter__(self) -> "FakeStream":
        return self

    def __next__(self) -> str:
        return next(self._lines)

    def close(self) -> None:
        self.closed = True


class FakeProcess:
    def __init__(self, lines: Iterable[str], exit_code: int) -> None:
        self.stdout = FakeStream(lines)
        self._exit_code = exit_code

    def wait(self) -> int:
        return self._exit_code


class AndroidBuildRetryTests(unittest.TestCase):
    MAVEN_CENTRAL_429 = (
        "Could not GET 'https://repo.maven.apache.org/maven2/org/jetbrains/kotlin/"
        "kotlin-stdlib/2.0.21/kotlin-stdlib-2.0.21.pom'. Received status code 429 "
        "from server: Too Many Requests\n"
    )
    PLUGINS_PORTAL_429 = (
        "Could not GET 'https://plugins.gradle.org/m2/org/jetbrains/kotlin/"
        "kotlin-gradle-plugins-bom/2.0.21/kotlin-gradle-plugins-bom-2.0.21.pom'. "
        "Received status code 429 from server: Too Many Requests\n"
    )

    def test_retry_classifier_requires_trusted_url_and_429_on_same_line(self) -> None:
        self.assertTrue(is_retryable_maven_429(self.MAVEN_CENTRAL_429))
        self.assertTrue(is_retryable_maven_429(self.PLUGINS_PORTAL_429))
        self.assertTrue(is_retryable_maven_429(self.MAVEN_CENTRAL_429.replace("GET", "HEAD")))
        negatives = (
            "Could not GET 'https://repo.maven.apache.org/maven2/item.pom'. Server reported 429 Too Many Requests\n",
            "Could not GET 'https://example.test/maven2/item.pom'. Received status code 429 from server: Too Many Requests\n",
            "Could not GET 'https://repo.maven.apache.org.evil/maven2/item.pom'. Received status code 429 from server: Too Many Requests\n",
            "Could not GET 'https://repo.maven.apache.org/maven2.evil/item.pom'. Received status code 429 from server: Too Many Requests\n",
            "Could not GET 'https://repo.maven.apache.org/maven2/item.pom'. Received status code 503 from server: Service Unavailable\n",
            "Could not GET 'https://repo.maven.apache.org/maven2/item.pom'. Received status code 503 from server: elsewhere Received status code 429 from server: Too Many Requests\n",
            "Could not GET 'https://repo.maven.apache.org/maven2/item.pom'.\n"
            "Received status code 429 from server: Too Many Requests\n",
            "Could not GET 'https://repo.maven.apache.org/maven2/item.pom'. Received status code 429\n",
            "Could not GET 'https://repo.maven.apache.org/maven2/item.pom'.\n",
            "Received status code 429 from server: Too Many Requests\n",
        )
        for diagnostic in negatives:
            with self.subTest(diagnostic=diagnostic):
                self.assertFalse(is_retryable_maven_429(diagnostic))

    def test_parser_preserves_every_command_argument_after_separator(self) -> None:
        log_path, command = parse_invocation(
            [
                "--log",
                "build/ci/logs/android-build.log",
                "--",
                "flutter",
                "build",
                "apk",
                "--release",
                "--target-platform",
                "android-arm,android-arm64,android-x64",
            ]
        )
        self.assertEqual(log_path, Path("build/ci/logs/android-build.log"))
        self.assertEqual(
            command,
            [
                "flutter",
                "build",
                "apk",
                "--release",
                "--target-platform",
                "android-arm,android-arm64,android-x64",
            ],
        )

    def test_success_runs_once_and_records_console_attempt_and_aggregate_logs(self) -> None:
        command = ["flutter", "build", "apk", "--release"]
        calls: list[list[str]] = []
        sleeps: list[float] = []
        process = FakeProcess(["build succeeded\n"], 0)
        processes = [process]

        def runner(actual_command: list[str], **kwargs: object) -> FakeProcess:
            calls.append(actual_command.copy())
            self.assertIs(kwargs["stderr"], subprocess.STDOUT)
            return processes.pop(0)

        with tempfile.TemporaryDirectory() as temporary:
            aggregate = Path(temporary) / "android-build.log"
            console = io.StringIO()
            result = run_build(
                command,
                aggregate,
                runner=runner,
                sleeper=sleeps.append,
                console=console,
            )
            attempt_one = attempt_log_path(aggregate, 1).read_text(encoding="utf-8")
            attempt_two_exists = attempt_log_path(aggregate, 2).exists()
            aggregate_text = aggregate.read_text(encoding="utf-8")

        self.assertEqual(result, 0)
        self.assertEqual(calls, [command])
        self.assertEqual(sleeps, [])
        for text in (attempt_one, aggregate_text, console.getvalue()):
            self.assertIn("build succeeded", text)
            self.assertIn(json_command(command), text)
        self.assertFalse(attempt_two_exists)
        self.assertTrue(process.stdout.closed)

    def test_real_child_combines_streams_and_preserves_exit_code(self) -> None:
        command = [
            sys.executable,
            "-c",
            "import sys; print('child stdout', flush=True); "
            "print('child stderr', file=sys.stderr, flush=True); sys.exit(7)",
        ]
        with tempfile.TemporaryDirectory() as temporary:
            aggregate = Path(temporary) / "android-build.log"
            console = io.StringIO()
            result = run_build(command, aggregate, console=console)
            attempt = attempt_log_path(aggregate, 1).read_text(encoding="utf-8")
            combined = aggregate.read_text(encoding="utf-8")
            second_attempt_exists = attempt_log_path(aggregate, 2).exists()

        self.assertEqual(result, 7)
        self.assertFalse(second_attempt_exists)
        for text in (console.getvalue(), combined, attempt):
            self.assertIn("child stdout", text.splitlines())
            self.assertIn("child stderr", text.splitlines())
            self.assertIn("exit code: 7", text)

    def test_unrelated_failure_runs_once_and_preserves_exit_code(self) -> None:
        command = ["flutter", "build", "apk", "--release"]
        calls: list[list[str]] = []
        sleeps: list[float] = []

        def runner(actual_command: list[str], **_: object) -> FakeProcess:
            calls.append(actual_command.copy())
            return FakeProcess(["Could not GET https://repo.maven.apache.org/maven2/item.pom\n"], 7)

        with tempfile.TemporaryDirectory() as temporary:
            result = run_build(
                command,
                Path(temporary) / "android-build.log",
                runner=runner,
                sleeper=sleeps.append,
                console=io.StringIO(),
            )

        self.assertEqual(result, 7)
        self.assertEqual(calls, [command])
        self.assertEqual(sleeps, [])

    def test_429_then_ordinary_compile_failure_stops_retrying(self) -> None:
        command = ["flutter", "build", "apk", "--release"]
        calls: list[list[str]] = []
        sleeps: list[float] = []
        processes = [
            FakeProcess([self.MAVEN_CENTRAL_429], 1),
            FakeProcess(["Execution failed for task :app:compileReleaseKotlin\n"], 17),
        ]

        def runner(actual_command: list[str], **_: object) -> FakeProcess:
            calls.append(actual_command.copy())
            return processes.pop(0)

        with tempfile.TemporaryDirectory() as temporary:
            aggregate = Path(temporary) / "android-build.log"
            result = run_build(
                command,
                aggregate,
                runner=runner,
                sleeper=sleeps.append,
                console=io.StringIO(),
            )
            second_attempt = attempt_log_path(aggregate, 2).read_text(encoding="utf-8")
            third_attempt_exists = attempt_log_path(aggregate, 3).exists()

        self.assertEqual(result, 17)
        self.assertEqual(calls, [command, command])
        self.assertEqual(sleeps, [RETRY_DELAYS_SECONDS[0]])
        self.assertIn("compileReleaseKotlin", second_attempt)
        self.assertFalse(third_attempt_exists)

    def test_matching_429_then_success_retries_after_first_backoff(self) -> None:
        command = ["flutter", "build", "apk", "--release"]
        calls: list[list[str]] = []
        sleeps: list[float] = []
        processes = [
            FakeProcess([self.MAVEN_CENTRAL_429], 1),
            FakeProcess(["build succeeded\n"], 0),
        ]

        def runner(actual_command: list[str], **_: object) -> FakeProcess:
            calls.append(actual_command.copy())
            return processes.pop(0)

        with tempfile.TemporaryDirectory() as temporary:
            aggregate = Path(temporary) / "android-build.log"
            console = io.StringIO()
            result = run_build(
                command,
                aggregate,
                runner=runner,
                sleeper=sleeps.append,
                console=console,
            )
            first = attempt_log_path(aggregate, 1).read_text(encoding="utf-8")
            second = attempt_log_path(aggregate, 2).read_text(encoding="utf-8")
            combined = aggregate.read_text(encoding="utf-8")

        self.assertEqual(result, 0)
        self.assertEqual(calls, [command, command])
        self.assertEqual(sleeps, [RETRY_DELAYS_SECONDS[0]])
        self.assertIn("Too Many Requests", first)
        self.assertIn("build succeeded", second)
        self.assertIn("attempt 1/3", combined)
        self.assertIn("attempt 2/3", combined)
        self.assertIn("build succeeded", console.getvalue())

    def test_exhaustion_returns_final_command_exit_and_keeps_each_attempt_log(self) -> None:
        command = ["flutter", "build", "apk", "--release"]
        calls: list[list[str]] = []
        sleeps: list[float] = []
        processes = [FakeProcess([self.MAVEN_CENTRAL_429], code) for code in (1, 2, 23)]

        def runner(actual_command: list[str], **_: object) -> FakeProcess:
            calls.append(actual_command.copy())
            return processes.pop(0)

        with tempfile.TemporaryDirectory() as temporary:
            aggregate = Path(temporary) / "android-build.log"
            result = run_build(
                command,
                aggregate,
                runner=runner,
                sleeper=sleeps.append,
                console=io.StringIO(),
            )
            attempts = [
                attempt_log_path(aggregate, index).read_text(encoding="utf-8")
                for index in range(1, MAX_ATTEMPTS + 1)
            ]
            combined = aggregate.read_text(encoding="utf-8")

        self.assertEqual(result, 23)
        self.assertEqual(calls, [command] * MAX_ATTEMPTS)
        self.assertEqual(sleeps, list(RETRY_DELAYS_SECONDS))
        for index, text in enumerate(attempts, start=1):
            self.assertIn(f"attempt {index}/{MAX_ATTEMPTS}", text)
            self.assertIn("Too Many Requests", text)
        self.assertIn("attempt 3 exit code: 23", combined)

    def test_stale_attempt_log_does_not_trigger_retry(self) -> None:
        command = ["flutter", "build", "apk", "--release"]
        calls: list[list[str]] = []
        sleeps: list[float] = []

        def runner(actual_command: list[str], **_: object) -> FakeProcess:
            calls.append(actual_command.copy())
            return FakeProcess(["ordinary compiler failure\n"], 9)

        with tempfile.TemporaryDirectory() as temporary:
            aggregate = Path(temporary) / "android-build.log"
            attempt_log_path(aggregate, 1).write_text(self.MAVEN_CENTRAL_429, encoding="utf-8")
            result = run_build(
                command,
                aggregate,
                runner=runner,
                sleeper=sleeps.append,
                console=io.StringIO(),
            )

        self.assertEqual(result, 9)
        self.assertEqual(calls, [command])
        self.assertEqual(sleeps, [])


def json_command(command: list[str]) -> str:
    import json

    return json.dumps(command, ensure_ascii=False)


if __name__ == "__main__":
    unittest.main()
