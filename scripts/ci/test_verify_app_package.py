#!/usr/bin/env python3
"""Hosted regression checks for release-package verification."""

from contextlib import redirect_stderr, redirect_stdout
import io
import json
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest
from unittest import mock
import zipfile

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import verify_app_package as package


def elf(abi="arm64-v8a", marker=b""):
    header = bytearray(64)
    header[:7] = b"\x7fELF\x02\x01\x01"
    header[16:18] = (3).to_bytes(2, "little")
    header[18:20] = {"arm64-v8a": 183, "x86_64": 62}[abi].to_bytes(2, "little")
    return bytes(header) + marker


def metadata(bundle=package.OHOS_BUNDLE_NAME, version="1.0.0"):
    return {
        "app": {"bundleName": bundle, "versionCode": 1000000, "versionName": version},
        "module": {"name": "entry", "type": "entry"},
    }


def pack_info(bundle=package.OHOS_BUNDLE_NAME, version="1.0.0"):
    return {
        "summary": {
            "app": {"bundleName": bundle, "version": {"code": 1000000, "name": version}},
            "modules": [{"distro": {"moduleName": "entry", "moduleType": "entry"}}],
        },
        "packages": [{"name": "entry-default", "moduleType": "entry"}],
    }


def hap_members(abis=("arm64-v8a",)):
    required, markers = package.ohos_requirements(abis)
    members = {name: b"payload" for name in required}
    for abi in abis:
        for library in package.OHOS_RUNTIME_LIBRARIES:
            name = f"libs/{abi}/{library}"
            members[name] = elf(abi, markers.get(name, b""))
    members["module.json"] = json.dumps(metadata()).encode()
    members["pack.info"] = json.dumps(pack_info()).encode()
    return members


def zip_bytes(members):
    target = io.BytesIO()
    with zipfile.ZipFile(target, "w", compression=zipfile.ZIP_DEFLATED) as archive:
        for name, data in members.items():
            archive.writestr(name, data)
    return target.getvalue()


class WindowsInstallerCleanupTests(unittest.TestCase):
    def test_cleanup_retries_winerror_32_and_33(self):
        clock = [0.0]
        observed = []
        sleeps = []

        def operation():
            if len(observed) < 2:
                number = (32, 33)[len(observed)]
                observed.append(number)
                error = OSError(f"sharing violation {number}")
                error.winerror = number
                raise error
            return "removed"

        def sleep(seconds):
            sleeps.append(seconds)
            clock[0] += seconds

        with mock.patch.object(package.time, "monotonic", side_effect=lambda: clock[0]), \
             mock.patch.object(package.time, "sleep", side_effect=sleep):
            self.assertEqual(package.retry_windows_cleanup(operation, timeout=1.0), "removed")

        self.assertEqual(observed, [32, 33])
        self.assertEqual(len(sleeps), 2)
        self.assertTrue(all(0 < seconds <= 0.25 for seconds in sleeps))

    def test_cleanup_does_not_retry_permanent_os_error(self):
        error = OSError("access denied")
        error.winerror = 5
        operation = mock.Mock(side_effect=error)
        with mock.patch.object(package.time, "sleep") as sleep:
            with self.assertRaises(OSError) as raised:
                package.retry_windows_cleanup(operation, timeout=1.0)

        self.assertIs(raised.exception, error)
        operation.assert_called_once_with()
        sleep.assert_not_called()

    def test_cleanup_deadline_raises_last_sharing_violation(self):
        clock = [0.0]
        errors = []

        def operation():
            error = OSError("sharing violation")
            error.winerror = 32
            errors.append(error)
            raise error

        def sleep(seconds):
            self.assertGreater(seconds, 0)
            self.assertLessEqual(seconds, 0.25)
            clock[0] += seconds

        with mock.patch.object(package.time, "monotonic", side_effect=lambda: clock[0]), \
             mock.patch.object(package.time, "sleep", side_effect=sleep):
            with self.assertRaises(OSError) as raised:
                package.retry_windows_cleanup(operation, timeout=0.5)

        self.assertEqual(len(errors), 2)
        self.assertIs(raised.exception, errors[-1])

    def test_cleanup_failure_fails_closed_on_success_path(self):
        destination = Path("owned-install-tree")
        transient_logs = [Path("install.log"), Path("uninstall.log")]
        cleanup_error = OSError("cleanup denied")
        attempted = []

        def cleanup_operation(operation, *args, **kwargs):
            return operation()

        def fail_tree_removal(path):
            attempted.append(path)
            raise cleanup_error

        def unlink(path, *args, **kwargs):
            attempted.append(path)

        with mock.patch.object(package, "retry_windows_cleanup",
                               side_effect=cleanup_operation), \
             mock.patch.object(package.shutil, "rmtree", side_effect=fail_tree_removal), \
             mock.patch.object(Path, "unlink", autospec=True, side_effect=unlink):
            with self.assertRaisesRegex(package.PackageError, "cleanup denied"):
                package.cleanup_windows_installer(destination, transient_logs)

        self.assertCountEqual(attempted, [destination, *transient_logs])

    def test_cleanup_diagnostic_preserves_primary_verification_failure(self):
        destination = Path("owned-install-tree")
        transient_logs = [Path("install.log"), Path("uninstall.log")]
        original = package.PackageError("installer payload verification failed")
        cleanup_error = OSError("transient log is still in use")
        attempted = []
        diagnostics = io.StringIO()

        def cleanup_operation(operation, *args, **kwargs):
            return operation()

        def fail_tree_removal(path):
            attempted.append(path)
            raise cleanup_error

        def unlink(path, *args, **kwargs):
            attempted.append(path)
            raise cleanup_error

        with mock.patch.object(package, "retry_windows_cleanup",
                               side_effect=cleanup_operation), \
             mock.patch.object(package.shutil, "rmtree", side_effect=fail_tree_removal), \
             mock.patch.object(Path, "unlink", autospec=True, side_effect=unlink), \
             redirect_stderr(diagnostics):
            with self.assertRaises(package.PackageError) as raised:
                try:
                    raise original
                except package.PackageError as error:
                    package.cleanup_windows_installer(
                        destination, transient_logs, original_error=error)
                    raise

        self.assertIs(raised.exception, original)
        self.assertCountEqual(attempted, [destination, *transient_logs])
        self.assertIn(str(cleanup_error), diagnostics.getvalue())
        self.assertNotIn("PASS", diagnostics.getvalue())

    @unittest.skipUnless(sys.platform == "win32", "requires Windows process-tree semantics")
    def test_wrapper_waits_for_child_that_outlives_uninstaller_parent(self):
        with tempfile.TemporaryDirectory(prefix="qfli-windows-wait-") as directory:
            root = Path(directory) / "paths with spaces"
            root.mkdir()
            script = root / "uninstaller-wrapper.ps1"
            marker = root / "descendant-finished.txt"
            started = root / "descendant-started.txt"
            child_code = (
                "import pathlib,sys,time\n"
                "pathlib.Path(sys.argv[2]).write_text('started', encoding='utf-8')\n"
                "time.sleep(2.5)\n"
                "pathlib.Path(sys.argv[1]).write_text('complete', encoding='utf-8')\n"
            )
            parent_code = (
                "import pathlib,subprocess,sys,time\n"
                "child = subprocess.Popen([sys.executable,'-c',sys.argv[1],"
                "sys.argv[2],sys.argv[3]], stdin=subprocess.DEVNULL,"
                "stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL,"
                "close_fds=True, creationflags=subprocess.CREATE_NO_WINDOW)\n"
                "deadline = time.monotonic() + 10\n"
                "started = pathlib.Path(sys.argv[3])\n"
                "while not started.exists():\n"
                "    if child.poll() is not None or time.monotonic() >= deadline:\n"
                "        sys.exit(27)\n"
                "    time.sleep(0.01)\n"
            )
            command = [sys.executable, "-c", parent_code, child_code,
                       str(marker), str(started)]
            argv, environment = package.windows_uninstaller_command(command, script)

            result = subprocess.run(argv, env=environment, check=False,
                                    capture_output=True, text=True, timeout=30)

            self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
            self.assertEqual(started.read_text(encoding="utf-8"), "started")
            self.assertEqual(marker.read_text(encoding="utf-8"), "complete")


class OhosPackageTests(unittest.TestCase):
    def setUp(self):
        self.output = redirect_stdout(io.StringIO())
        self.output.__enter__()
        self.addCleanup(self.output.__exit__, None, None, None)
        self.temp = tempfile.TemporaryDirectory(prefix="qfli-ohos-package-test-")
        self.addCleanup(self.temp.cleanup)
        self.root = Path(self.temp.name)

    def check_hap(self, members, abis=None):
        path = self.root / "entry.hap"
        path.write_bytes(zip_bytes(members))
        sizes, read, close = package.verify("ohos", path, abis)
        self.addCleanup(close)
        return sizes, read

    def check_app(self, members=None, nested=None, info=None, extras=None):
        members = hap_members() if members is None else members
        reference = self.check_hap(members)
        contents = {
            "entry-default.hap": zip_bytes(members if nested is None else nested),
            "pack.info": json.dumps(pack_info() if info is None else info).encode(),
        }
        contents.update(extras or {})
        path = self.root / "web.app"
        path.write_bytes(zip_bytes(contents))
        package.verify_ohos_app(path, reference, ["arm64-v8a"])

    def test_arm64_runtime(self):
        self.check_hap(hap_members())

    def test_dependency_only_x86_64_is_not_claimed_as_a_runtime(self):
        members = hap_members()
        members["libs/x86_64/libplugin.so"] = elf("x86_64")
        self.check_hap(members)

    def test_dependency_only_abi_still_requires_matching_elf(self):
        members = hap_members()
        members["libs/x86_64/libplugin.so"] = elf("arm64-v8a")
        with self.assertRaisesRegex(package.PackageError, "ELF64 shared library for x86_64"):
            self.check_hap(members)

    def test_every_requested_runtime_library_remains_required(self):
        for library in package.OHOS_RUNTIME_LIBRARIES:
            with self.subTest(library=library):
                members = hap_members()
                del members[f"libs/arm64-v8a/{library}"]
                with self.assertRaisesRegex(package.PackageError, "missing member"):
                    self.check_hap(members)

    def test_partial_extra_runtime_abi_fails(self):
        members = hap_members()
        members["libs/x86_64/libapp.so"] = elf("x86_64")
        with self.assertRaisesRegex(package.PackageError, "runtime ABI set|ABI x86_64 is missing"):
            self.check_hap(members)

    def test_complete_but_unrequested_extra_runtime_fails(self):
        with self.assertRaisesRegex(package.PackageError, "runtime ABI set"):
            self.check_hap(hap_members(("arm64-v8a", "x86_64")))

    def test_explicit_dual_abi_requires_both_complete_runtimes(self):
        self.check_hap(hap_members(("arm64-v8a", "x86_64")), ["arm64-v8a", "x86_64"])

    def test_wrong_machine_fails(self):
        members = hap_members()
        members["libs/arm64-v8a/libapp.so"] = elf("x86_64")
        with self.assertRaisesRegex(package.PackageError, "ELF64 shared library for arm64-v8a"):
            self.check_hap(members)

    def test_non_shared_elf_fails(self):
        members = hap_members()
        binary = bytearray(elf())
        binary[16:18] = (2).to_bytes(2, "little")
        members["libs/arm64-v8a/libapp.so"] = bytes(binary)
        with self.assertRaisesRegex(package.PackageError, "ELF64 shared library"):
            self.check_hap(members)

    def test_native_markers_remain_required(self):
        for library in ("libqfli_nginx_napi.so", "libqfli_web_syntax.so"):
            with self.subTest(library=library):
                members = hap_members()
                members[f"libs/arm64-v8a/{library}"] = elf()
                with self.assertRaisesRegex(package.PackageError, "content marker"):
                    self.check_hap(members)

    def test_process_nginx_stays_forbidden(self):
        members = hap_members()
        members["libs/arm64-v8a/libnginx_exec.so"] = elf()
        with self.assertRaisesRegex(package.PackageError, "forbidden process Nginx"):
            self.check_hap(members)

    def test_wrong_bundle_fails(self):
        members = hap_members()
        members["module.json"] = json.dumps(metadata("com.example.wrong")).encode()
        with self.assertRaisesRegex(package.PackageError, "requires bundleName"):
            self.check_hap(members)

    def test_matching_app(self):
        self.check_app()

    def test_app_allows_regenerated_pack_info_not_changed_payload(self):
        nested = hap_members()
        nested_info = pack_info()
        nested_info["packages"][0]["deliveryWithInstall"] = True
        nested["pack.info"] = json.dumps(nested_info, indent=2).encode()
        self.check_app(nested=nested)

    def test_app_rejects_changed_payload(self):
        nested = hap_members()
        nested["resources/rawfile/flutter_assets/AssetManifest.bin"] = b"changed"
        with self.assertRaisesRegex(package.PackageError, "differ between"):
            self.check_app(nested=nested)

    def test_app_rejects_added_payload(self):
        nested = hap_members()
        nested["unexpected.txt"] = b"extra"
        with self.assertRaisesRegex(package.PackageError, "member set differs"):
            self.check_app(nested=nested)

    def test_app_rejects_missing_pack_info(self):
        nested = hap_members()
        del nested["pack.info"]
        with self.assertRaisesRegex(package.PackageError, "member set differs"):
            self.check_app(nested=nested)

    def test_app_rechecks_nested_runtime(self):
        nested = hap_members()
        nested["libs/arm64-v8a/libapp.so"] = elf("x86_64")
        with self.assertRaisesRegex(package.PackageError, "ELF64 shared library for arm64-v8a"):
            self.check_app(nested=nested)

    def test_app_rejects_wrong_outer_identity(self):
        with self.assertRaisesRegex(package.PackageError, "requires bundleName"):
            self.check_app(info=pack_info("com.example.wrong"))

    def test_app_rejects_wrong_version(self):
        with self.assertRaisesRegex(package.PackageError, "version differs"):
            self.check_app(info=pack_info(version="2.0.0"))

    def test_app_rejects_second_hap_or_hsp(self):
        for extra in ("second.hap", "library.hsp"):
            with self.subTest(extra=extra):
                with self.assertRaisesRegex(package.PackageError, "exactly one HAP and no HSP"):
                    self.check_app(extras={extra: b"unexpected"})


if __name__ == "__main__":
    unittest.main()
