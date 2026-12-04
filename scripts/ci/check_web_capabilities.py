#!/usr/bin/env python3
"""Stage and compare both Web platform resources with the accepted Core producer."""

import hashlib
import json
import os
from pathlib import Path
import subprocess
import sys


ACCEPTED_CORE = "97cad7ed134f6f9f3f1dae00a1a4a51586b4a524"
WEB_PRODUCT = {
    "id": "qflistudio-web",
    "primaryLanguage": "web",
    "androidExtensionId": "com.azurekiln.qfli.web.toolchain",
    "ohosBundleName": "com.azurekiln.qfli.web",
}


def require(condition, message):
    if not condition:
        raise SystemExit(f"Web capability staging: {message}")


def check_catalog(core):
    subprocess.run([sys.executable, "-B", "tool/interop/generate_catalog.py", "--check",
                    "--core-root", core], cwd=core, check=True, timeout=60)
    catalog = json.loads((core / "interop/catalog/toolchain-products.generated.json").read_bytes())
    web_rows = [row for row in catalog["products"] if row["id"] == WEB_PRODUCT["id"]]
    require(web_rows == [WEB_PRODUCT], f"unexpected generated Web catalog row: {web_rows}")
    print("Web catalog identity:", json.dumps(web_rows[0], sort_keys=True), flush=True)


def check_web_profile(canonical):
    # Core validates the complete schema. These checks pin what Web advertises.
    document = json.loads(canonical)
    require(document["schema"] == 1 and document["revision"] == 1
            and document["protocol"] == "qfli-toolchain/1"
            and document["language"] == WEB_PRODUCT["primaryLanguage"]
            and document["languages"] == [WEB_PRODUCT["primaryLanguage"]],
            "expected revision 1 and Web as the sole language")
    for name, owner in (("android", "caller"), ("ohos", "receiver")):
        profile = document["platforms"][name]
        require(profile["actions"] == [] and profile["commands"] == {}
                and profile["delivery"] == "none" and profile["nestedPath"] is False
                and profile["presentation"] == owner, f"unexpected {name} capability profile")


def produce(core, source, output, digest_file):
    command = ["dart", "run", "tool/interop/canonicalize_capabilities.dart",
               "--input", source, "--output", output, "--digest-output", digest_file]
    subprocess.run(command, cwd=core, check=True, timeout=180)
    subprocess.run([*command, "--check"], cwd=core, check=True, timeout=180)
    canonical, digest = output.read_bytes(), digest_file.read_bytes()
    require(canonical.endswith(b"}"), f"unexpected final canonical byte at {output}")
    require(digest == hashlib.sha256(canonical).hexdigest().encode("ascii"),
            f"digest must equal the 64 lowercase ASCII SHA-256 bytes at {digest_file}")
    return canonical, digest


def main():
    require(os.environ.get("GITHUB_ACTIONS") == "true"
            and os.environ.get("RUNNER_ENVIRONMENT") == "github-hosted",
            "requires a GitHub-hosted Actions runner")
    require(len(sys.argv) == 4, "usage: check_web_capabilities.py CORE INPUT STAGE_DIR")
    core = Path(sys.argv[1]).resolve(strict=True)
    source = Path(sys.argv[2]).resolve(strict=True)
    stage = Path(sys.argv[3]).resolve()
    require(Path(os.environ["RUNNER_TEMP"]).resolve(strict=True) in stage.parents,
            "stage directory must be under RUNNER_TEMP")
    stage.mkdir(parents=True, exist_ok=True)
    require(not any(stage.iterdir()), "stage directory must be empty")
    actual_core = subprocess.check_output(["git", "-C", core, "rev-parse", "HEAD"],
                                          text=True, timeout=30).strip()
    require(actual_core == ACCEPTED_CORE, f"unexpected Core checkout {actual_core}")
    check_catalog(core)

    android, android_digest = produce(
        core, source, stage / "android/assets/qfli-toolchain/capabilities.json",
        stage / "android.sha256")
    ohos, ohos_digest = produce(
        core, source, stage / "ohos/resources/rawfile/qfli-toolchain/capabilities.json",
        stage / "ohos.sha256")
    require(android == ohos and android_digest == ohos_digest, "platform outputs differ")
    check_web_profile(android)
    print(f"Web capability staging passed with Core {actual_core}. Android and OHOS each "
          f"contain {len(android)} canonical bytes with SHA-256 {android_digest.decode('ascii')}.",
          flush=True)


if __name__ == "__main__":
    main()
