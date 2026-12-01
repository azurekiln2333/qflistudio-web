#!/usr/bin/env python3
"""Hosted regression checks for OHOS release-package validation."""

from contextlib import redirect_stdout
import io
import json
from pathlib import Path
import sys
import tempfile
import unittest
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
