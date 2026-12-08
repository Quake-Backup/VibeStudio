#!/usr/bin/env python3
from __future__ import annotations

import argparse
import hashlib
import json
import subprocess
import sys
import tempfile
import zipfile
from pathlib import Path


REQUIRED_PACKAGE_FILES = [
    "licenses/external/audio/portaudio/LICENSE.txt",
    "licenses/external/audio/portaudio/SLOPSTUDIO.md",
    "licenses/external/audio/portaudio/UPSTREAM.json",
    "README.md",
    "VERSION",
    "docs/CREDITS.md",
    "docs/OFFLINE_USER_GUIDE.md",
    "docs/PACKAGING.md",
    "docs/html/index.html",
    "docs/html/assets/style.css",
    "docs/html/assets/app.js",
    "docs/html/assets/search-index.js",
    "licenses/THIRD_PARTY_LICENSES.md",
    "licenses/docs/CREDITS.md",
    "licenses/external/audio/r8brain-free-src/LICENSE",
    "licenses/external/audio/r8brain-free-src/LICENSE-OOURA.txt",
    "licenses/external/audio/r8brain-free-src/SLOPSTUDIO.md",
    "licenses/external/audio/r8brain-free-src/UPSTREAM.json",
    "licenses/external/audio/libebur128/COPYING",
    "licenses/external/audio/libebur128/SLOPSTUDIO.md",
    "licenses/external/audio/libebur128/UPSTREAM.json",
    "licenses/external/audio/libebur128/doc/license/R128Scan.txt",
    "licenses/external/audio/libebur128/doc/license/queue.txt",
    "licenses/external/audio/dr_libs/LICENSE",
    "licenses/external/audio/dr_libs/SLOPSTUDIO.md",
    "licenses/external/audio/dr_libs/UPSTREAM.json",
    "licenses/external/audio/libogg/COPYING",
    "licenses/external/audio/libogg/SLOPSTUDIO.md",
    "licenses/external/audio/libogg/UPSTREAM.json",
    "licenses/external/audio/libvorbis/COPYING",
    "licenses/external/audio/libvorbis/SLOPSTUDIO.md",
    "licenses/external/audio/libvorbis/UPSTREAM.json",
    "licenses/external/graphics/vulkan-headers/LICENSE.md",
    "licenses/external/graphics/vulkan-headers/LICENSES/Apache-2.0.txt",
    "licenses/external/graphics/vulkan-headers/SLOPSTUDIO.md",
    "licenses/external/graphics/vulkan-headers/UPSTREAM.json",
    "licenses/external/compilers/SlopMap2/COPYING",
    "licenses/external/compilers/SlopMap3/COPYING",
    "licenses/external/compilers/SlopMap3/LICENSE",
    "licenses/external/compilers/ZDBSP/COPYING",
    "licenses/external/compilers/ZokumBSP/COPYING",
    "platform/README.txt",
    "CHECKSUMS.sha256",
    "i18n/README.md",
    "i18n/slopstudio_en.ts",
    "i18n/slopstudio_pseudo.ts",
    "samples/README.md",
]


def fail(message: str) -> int:
    print(message, file=sys.stderr)
    return 1


def host_target() -> str:
    if sys.platform.startswith("win"):
        return "windows"
    if sys.platform == "darwin":
        return "macos"
    return "linux"


def main() -> int:
    parser = argparse.ArgumentParser(description="Smoke-test a current-platform portable package.")
    parser.add_argument("--binary", required=True, help="Built slopstudio executable to package.")
    parser.add_argument("--compiled-translations", type=Path, help="Require compiled application catalogs from this directory.")
    parser.add_argument("--docs-site", type=Path, help="Pre-built HTML documentation site to pass to package_portable.py.")
    args = parser.parse_args()

    repo_root = Path(__file__).resolve().parents[1]
    binary = Path(args.binary).resolve()
    if not binary.exists():
        return fail(f"Binary not found: {binary}")

    with tempfile.TemporaryDirectory(prefix="slopstudio-package-") as temp_dir:
        command = [
            sys.executable,
            str(repo_root / "scripts" / "package_portable.py"),
            "--binary",
            str(binary),
            "--output",
            temp_dir,
            "--archive",
            "--target-platform",
            "current",
        ]
        if args.compiled_translations is not None:
            command += ["--compiled-translations", str(args.compiled_translations.resolve())]
        if args.docs_site is not None:
            command += ["--docs-site", str(args.docs_site.resolve())]
        process = subprocess.run(command, text=True, capture_output=True, check=False)
        if process.returncode != 0:
            print(process.stdout, file=sys.stderr)
            print(process.stderr, file=sys.stderr)
            return process.returncode

        staged_dirs = [path for path in Path(temp_dir).iterdir() if path.is_dir()]
        archives = [path for path in Path(temp_dir).iterdir() if path.suffix == ".zip"]
        if len(staged_dirs) != 1:
            return fail(f"Expected one staged package directory, found {len(staged_dirs)}")
        if len(archives) != 1:
            return fail(f"Expected one package archive, found {len(archives)}")

        package_dir = staged_dirs[0]
        manifest_path = package_dir / "package-manifest.json"
        if not manifest_path.exists():
            return fail(f"Missing package manifest: {manifest_path}")
        manifest = json.loads(manifest_path.read_text(encoding="utf-8"))
        if manifest.get("schemaVersion") != 2:
            return fail("Expected package manifest schemaVersion 2")
        if manifest.get("targetPlatform") != host_target():
            return fail(f"Expected current target platform {host_target()}, got {manifest.get('targetPlatform')}")
        if manifest.get("externalCompilersBundled") is not False:
            return fail("Expected compiler executable bundling to remain disabled in the portable package")
        if manifest.get("offlineUserGuide") != "docs/OFFLINE_USER_GUIDE.md":
            return fail("Expected offline user guide to be recorded in the manifest")
        if manifest.get("htmlDocumentation") != "docs/html/index.html":
            return fail("Expected HTML documentation to be recorded in the manifest")
        if manifest.get("licenseBundle") != "licenses/THIRD_PARTY_LICENSES.md":
            return fail("Expected third-party license bundle to be recorded in the manifest")
        if manifest.get("localizationCatalogRoot") != "i18n":
            return fail("Expected localization catalog root to be recorded in the manifest")
        if len(manifest.get("includedLocalizationCatalogs", [])) < 48:
            return fail("Expected 20 localization target catalogs plus pseudo catalog in the manifest")
        staged_binary = package_dir / "bin" / binary.name
        if not staged_binary.exists():
            return fail(f"Missing staged binary: {staged_binary}")
        for relative in REQUIRED_PACKAGE_FILES:
            if not (package_dir / relative).exists():
                return fail(f"Missing packaged file: {relative}")
        manual_nav = json.loads((repo_root / "docs" / "manual" / "manual.json").read_text(encoding="utf-8"))
        html_pages = [f"docs/html/{slug}.html" for section in manual_nav["sections"] for slug in section["pages"]]
        for relative in html_pages:
            if not (package_dir / relative).is_file():
                return fail(f"Missing packaged HTML manual page: {relative}")
        checksums = (package_dir / "CHECKSUMS.sha256").read_text(encoding="utf-8")
        if "package-manifest.json" not in checksums:
            return fail("Expected package manifest to be covered by CHECKSUMS.sha256")
        if "docs/html/index.html" not in checksums:
            return fail("Expected HTML documentation to be covered by CHECKSUMS.sha256")
        if "i18n/slopstudio_en.ts" not in checksums:
            return fail("Expected localization catalogs to be covered by CHECKSUMS.sha256")
        compiled = manifest.get("compiledLocalization", {})
        directory = (args.compiled_translations if args.compiled_translations is not None else binary.parent.parent / "i18n").resolve()
        expected = {f"i18n/{source.stem}.qm": directory / f"{source.stem}.qm"
                    for source in (repo_root / "i18n").glob("slopstudio_*.ts")
                    if (directory / f"{source.stem}.qm").is_file()}
        if set(compiled.get("catalogs", [])) != set(expected):
            return fail("Packaged compiled catalog inventory does not match the selected build")
        if args.compiled_translations is not None and compiled.get("status") != "complete":
            return fail("Required compiled translation set is incomplete")
        with zipfile.ZipFile(archives[0]) as archive:
            archive_names = set(archive.namelist())
            for relative in (*html_pages, "docs/html/assets/style.css", "docs/html/assets/app.js", "docs/html/assets/search-index.js"):
                if f"{package_dir.name}/{relative}" not in archive_names:
                    return fail(f"HTML documentation file is missing from package archive: {relative}")
            for relative, source in expected.items():
                wanted = hashlib.sha256(source.read_bytes()).hexdigest()
                if hashlib.sha256((package_dir / relative).read_bytes()).hexdigest() != wanted:
                    return fail(f"Packaged compiled catalog differs: {relative}")
                if f"{wanted}  {relative}" not in checksums:
                    return fail(f"Compiled catalog is missing from checksums: {relative}")
                if hashlib.sha256(archive.read(f"{package_dir.name}/{relative}")).hexdigest() != wanted:
                    return fail(f"Archived compiled catalog differs: {relative}")

    print("Portable packaging validated.")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
