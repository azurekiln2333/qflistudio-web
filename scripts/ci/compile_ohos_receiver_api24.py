#!/usr/bin/env python3
"""Compile the accepted Core ArkTS receiver with Web's verified hosted API 24 SDK."""

import hashlib
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys
import tempfile
from zipfile import ZipFile


# Recorded by Core at d45a0415 in the archived accepted-merge-receipt.md.
MANIFEST_SHA256 = "075d71ab737c731414a804c094583484210efeb0ddd045df2e9f045a68c497de"


def require(ok, message):
    if not ok:
        raise SystemExit(f"OHOS receiver compile: {message}")


def git(path, *args):
    return subprocess.check_output(["git", "-C", str(path), *args],
                                   text=True, timeout=30).strip()


def sha256(data):
    return hashlib.sha256(data).hexdigest()


def prepare_fixture(core, ref, project):
    interop = core / "tool/interop"
    shutil.copytree(interop / "arkts_fixture", project)
    profile_path = project / "build-profile.json5"
    profile = json.loads(profile_path.read_bytes())
    require(profile["app"]["signingConfigs"] == [], "expected unsigned fixture")
    product, = profile["app"]["products"]
    product.update(compatibleSdkVersion="5.1.0(18)", compileSdkVersion="6.1.1(24)",
                   targetSdkVersion="6.1.1(24)")
    profile_path.write_text(json.dumps(profile, indent=2) + "\n", encoding="utf-8")

    ets = project / "entry/src/main/ets"
    sync = [sys.executable, "-B", interop / "sync_ohos_receiver.py", "--core-root", core,
            "--core-ref", ref, "--consumer-root", ets]
    subprocess.run([*sync, "--sync"], check=True, timeout=60)
    subprocess.run([*sync, "--check"], check=True, timeout=60)
    shared = ets / "interop/shared/core"
    manifest_bytes = (shared / "CORE-SOURCE-MANIFEST.json").read_bytes()
    digest = sha256(manifest_bytes)
    require(digest == MANIFEST_SHA256 and
            (shared / "CORE-SOURCE.sha256").read_bytes() == (digest + "\n").encode("ascii"),
            "synchronized manifest differs from the accepted Core receipt")
    manifest = json.loads(manifest_bytes)
    require(manifest["sourceRevision"] == ref, "synchronized source revision differs")
    print(f"CORE-SOURCE-MANIFEST.json {manifest_bytes.decode('utf-8')}\n"
          f"CORE-SOURCE.sha256 {digest}", flush=True)

    expected = sorted(str(Path(item["path"]).with_suffix("")) for item in manifest["files"])
    roots = (ets / "receiver_compile_roots.ets").read_text(encoding="utf-8")
    imports = re.findall(r"^import '\./interop/shared/core/([^']+)';$", roots, re.MULTILINE)
    require(sorted(imports) == expected, "fixture imports differ from synchronized modules")
    anchor = (ets / "entryability/CompileContractAbility.ets").read_text(encoding="utf-8")
    require("from '../receiver_compile_roots'" in anchor and "requireAllReceiverModules();" in anchor
            and "createHost(ports: ReceiverPorts): InteropReceiverHost" in anchor
            and "return createInteropReceiverHost(ports);" in anchor,
            "compile ability must reference all modules and type-check the receiver factory")
    return sync


def link_bundled_packages(tools, project):
    # The API 24 archive pins these packages by bytes. Its internal versions
    # are independent of the versions bundled with Core's API 26 SDK.
    entries = {"@ohos/hvigor": "bin/hvigor.js", "@ohos/hvigor-ohos-plugin": "index.js"}
    modules = project / "node_modules/@ohos"
    modules.mkdir(parents=True)
    found = {}
    for manifest_path in tools.rglob("package.json"):
        try:
            package = json.loads(manifest_path.read_bytes())
        except (UnicodeDecodeError, json.JSONDecodeError):
            continue
        name = package.get("name") if isinstance(package, dict) else None
        if not isinstance(name, str) or name not in entries:
            continue
        directory = manifest_path.parent.resolve(strict=True)
        entry = (directory / entries[name]).resolve(strict=True)
        require(manifest_path.resolve().is_relative_to(tools) and directory.is_relative_to(tools)
                and entry.is_relative_to(directory) and entry.is_file(),
                f"expected bundled {name} package and entry under {tools}")
        require(name not in found, f"duplicate bundled {name} at {directory}")
        require(isinstance(package.get("version"), str) and package["version"],
                f"missing version for bundled {name}")
        print(f"Using {name} {package['version']} at {entry.relative_to(tools)}", flush=True)
        (project / "node_modules" / name).symlink_to(directory, target_is_directory=True)
        found[name] = entry
    require(found.keys() == entries.keys(), f"missing bundled packages: {entries.keys() - found.keys()}")
    return found["@ohos/hvigor"]


def assemble(project, state, sdk, node, hvigor):
    # Keep resolver state private to this compilation. Any attempted package
    # installation fails instead of changing the compiler or plugin source.
    blocked = state / "no-install"
    blocked.mkdir()
    for name in ("npm", "npx", "ohpm", "pnpm", "yarn", "corepack"):
        (blocked / name).symlink_to("/bin/false")
    env = os.environ.copy()
    env.pop("NODE_OPTIONS", None)
    env.update(PATH=os.pathsep.join((str(blocked), str(node.parent), env["PATH"])),
               NODE_PATH=str(project / "node_modules"), OHOS_NDK_HOME=str(sdk / "default/openharmony"),
               HVIGOR_USER_HOME=str(state / "hvigor"), XDG_CACHE_HOME=str(state / "cache"),
               npm_config_offline="true", npm_config_registry="http://127.0.0.1:9",
               npm_config_cache=str(state / "npm"), ohpmBin=str(blocked / "ohpm"))
    hap = project / "entry/build/default/outputs/default/entry-default-unsigned.hap"
    require(not hap.exists(), "fixture already contains a compiled HAP")
    subprocess.run(["timeout", "--kill-after=15s", "10m", node, hvigor, "assembleHap",
                    "--mode", "module", "-p", "module=entry@default", "-p", "product=default",
                    "--analyze=normal"], cwd=project, env=env, check=True)
    return hap


def main():
    require(os.environ.get("GITHUB_ACTIONS") == "true"
            and os.environ.get("RUNNER_ENVIRONMENT") == "github-hosted"
            and os.environ.get("RUNNER_OS") == "Linux" and os.environ.get("RUNNER_ARCH") == "X64",
            "requires a GitHub-hosted Linux X64 runner")
    require(len(sys.argv) == 2, "usage: compile_ohos_receiver_api24.py CORE_CHECKOUT")
    runner = Path(os.environ["RUNNER_TEMP"]).resolve(strict=True)
    core = Path(sys.argv[1]).resolve(strict=True)
    require(runner in core.parents, "receiver checkout must be inside RUNNER_TEMP")
    ref = os.environ["RECEIVER_CORE_REF"]
    require(re.fullmatch("[0-9a-f]{40}", ref) and git(core, "rev-parse", "HEAD") == ref
            and git(core, "rev-parse", "--abbrev-ref", "HEAD") == "HEAD",
            "expected a detached checkout of the pinned receiver")
    require(not git(core, "status", "--porcelain", "--ignored", "--untracked-files=all", "--",
                    "tool/interop/arkts_fixture", "tool/interop/sync_ohos_receiver.py"),
            "Core fixture or synchronization script differs from the checkout")

    sdk = Path(os.environ["DEVECO_SDK_HOME"]).resolve(strict=True)
    tools = sdk.parent
    require(tools.is_relative_to(runner / "ohos-tools/unpacked"), "unexpected SDK install root")
    sdk_info = json.loads((sdk / "default/sdk-pkg.json").read_bytes())["data"]
    require(str(sdk_info["apiVersion"]) == "24", f"unexpected SDK metadata: {sdk_info}")
    archive_hash = os.environ["QFLI_OHOS_VERIFIED_TOOLS_SHA256"]
    require(re.fullmatch("[0-9a-f]{64}", archive_hash) and archive_hash == os.environ["OHOS_TOOLS_SHA256"],
            "installed tools digest differs from the pinned archive")
    node = (tools / "tool/node/bin/node").resolve(strict=True)
    require(node.is_relative_to(tools), "Node is outside the verified tools")
    node_version = subprocess.check_output([node, "--version"], text=True, timeout=10).strip()
    web_sha = git(Path(os.environ["GITHUB_WORKSPACE"]), "rev-parse", "HEAD")
    print(f"Web checkout {web_sha}; receiver Core {ref}; product Core pin {os.environ['QFLI_CORE_REF']}; "
          f"Flutter pin {os.environ['QFLI_FLUTTER_REVISION']}\nTools {os.environ['OHOS_TOOLS_BASE']}; "
          f"verified archive SHA-256 {archive_hash}; SDK {sdk_info['version']} API 24; Node {node_version}",
          flush=True)

    with tempfile.TemporaryDirectory(prefix="web-receiver-api24-", dir=runner) as name:
        work = Path(name)
        project = work / "fixture"
        sync = prepare_fixture(core, ref, project)
        hvigor = link_bundled_packages(tools, project)
        hap = assemble(project, work, sdk, node, hvigor)
        subprocess.run([*sync, "--check"], check=True, timeout=60)
        with ZipFile(hap) as archive:
            module = json.loads(archive.read("module.json"))
            app = module["app"]
            require(app["bundleName"] == "com.azurekiln.qfli.core.receiverfixture"
                    and module["module"]["mainElement"] == "CompileContractAbility"
                    and archive.read("ets/modules.abc"), "fixture metadata or compiled bytecode is missing")
            print(f"Packaged compileSdkVersion={app['compileSdkVersion']}, "
                  f"minAPIVersion={app['minAPIVersion']}, targetAPIVersion={app['targetAPIVersion']}", flush=True)
            require(app["compileSdkVersion"] == sdk_info["version"] and
                    app["minAPIVersion"] == 50100018 and app["targetAPIVersion"] == 60101024,
                    "HAP does not record the verified SDK, API 18 minimum and API 24 target")
        print(f"Unsigned API 24 compile fixture {hap.name}: {hap.stat().st_size} bytes; "
              f"SHA-256 {sha256(hap.read_bytes())}", flush=True)


if __name__ == "__main__":
    main()
