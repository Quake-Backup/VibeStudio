#!/usr/bin/env python3
from __future__ import annotations

import argparse
import hashlib
import json
import os
import platform
import shutil
import stat
import subprocess
import sys
import tempfile
from datetime import datetime, timezone
from pathlib import Path

HTML_DOCS_REQUIRED_FILES = (
    "index.html",
    "assets/style.css",
    "assets/app.js",
    "assets/search-index.js",
)


TARGETS: dict[str, dict[str, object]] = {
    "windows": {
        "displayName": "Windows",
        "archiveName": "win64",
        "launcherNotes": [
            "Launch bin/slopstudio.exe after running the package on a Windows machine with the Qt runtime staged by windeployqt.",
            "Portable packages do not modify game installs or source projects until the user chooses an explicit write/export action.",
        ],
        "deploymentTool": "windeployqt",
    },
    "macos": {
        "displayName": "macOS",
        "archiveName": "macos",
        "launcherNotes": [
            "Launch the staged binary or app bundle after macdeployqt has copied the Qt frameworks for this target.",
            "Unsigned local packages may require an explicit user-approved launch on a test machine.",
        ],
        "deploymentTool": "macdeployqt",
    },
    "linux": {
        "displayName": "Linux",
        "archiveName": "linux",
        "launcherNotes": [
            "Launch bin/slopstudio after staging the Qt runtime through the distribution package, linuxdeploy, AppImage, or another documented Linux deployment path.",
            "Run the CLI smoke commands from this README before publishing a Linux artifact.",
        ],
        "deploymentTool": "linuxdeploy/AppImage or distribution packaging",
    },
}

CANONICAL_DOCS = [
    "README.md",
    "CHANGELOG.md",
    "docs/manual/index.md",
    "docs/OFFLINE_USER_GUIDE.md",
    "docs/RELEASE_CANDIDATE.md",
    "docs/PACKAGING.md",
    "docs/ARCHITECTURE.md",
    "docs/STACK.md",
    "docs/DEPENDENCIES.md",
    "docs/CREDITS.md",
    "docs/SUPPORT_MATRIX.md",
    "docs/ACCESSIBILITY_LOCALIZATION.md",
    "docs/INITIAL_SETUP.md",
    "docs/ROADMAP.md",
]

COMPILER_LICENSE_SOURCES = [
    ("SlopMap2", "external/compilers/slopmap2/COPYING"),
    ("SlopMap3", "external/compilers/slopmap3/COPYING"),
    # NetRadiant Custom's per-component licence summary, which SlopMap3 keeps.
    ("SlopMap3", "external/compilers/slopmap3/LICENSE"),
    ("ZDBSP", "external/compilers/zdbsp/COPYING"),
    ("ZokumBSP", "external/compilers/zokumbsp/src/COPYING"),
]


def repo_root() -> Path:
    return Path(__file__).resolve().parents[1]


def read_version(root: Path) -> str:
    return (root / "VERSION").read_text(encoding="utf-8").strip()


def host_target() -> str:
    system = platform.system().lower()
    if system == "windows":
        return "windows"
    if system == "darwin":
        return "macos"
    if system == "linux":
        return "linux"
    return "linux"


def host_architecture() -> str:
    return (platform.machine().lower() or "unknown").replace("amd64", "x86_64")


# Windows refuses paths longer than MAX_PATH (260 with the terminator) unless
# long paths are enabled machine-wide, and Explorer's ZIP extraction never
# accepts them, so a staged tree must stay inside the limit on every host.
MAX_PACKAGE_PATH = 259
IGNORED_TREE_NAMES = ("__pycache__",)
IGNORED_TREE_SUFFIXES = (".pyc",)


def check_destination_length(source: Path, destination: Path) -> None:
    if len(str(destination)) <= MAX_PACKAGE_PATH:
        return
    raise ValueError(
        f"Package path is too long for Windows ({len(str(destination))} characters, limit {MAX_PACKAGE_PATH}): "
        f"{source} would be staged at {destination}. Shorten the output directory or leave the file out of the package."
    )


def copy_path(source: Path, destination: Path) -> None:
    if source.is_dir():
        if destination.exists():
            shutil.rmtree(destination)
        shutil.copytree(source, destination, ignore=shutil.ignore_patterns("__pycache__", "*.pyc"))
        return
    destination.parent.mkdir(parents=True, exist_ok=True)
    shutil.copy2(source, destination)


def tracked_files(root: Path, relative: str) -> list[Path] | None:
    """Files git tracks under root/relative, or None when root is not a git
    checkout (a source archive, say) or git cannot be run."""
    if not (root / ".git").exists():
        return None
    try:
        result = subprocess.run(["git", "-C", str(root), "ls-files", "-z", "--cached", "--", relative],
                                capture_output=True, check=False)
    except OSError:
        return None
    if result.returncode != 0:
        return None
    files = [root / entry.decode("utf-8", "surrogateescape") for entry in result.stdout.split(b"\0") if entry]
    return [path for path in files if path.is_file()]


def working_tree_files(directory: Path) -> list[Path]:
    files: list[Path] = []
    for parent, directories, names in os.walk(directory):
        directories[:] = sorted(name for name in directories if name not in IGNORED_TREE_NAMES)
        for name in sorted(names):
            if name.endswith(IGNORED_TREE_SUFFIXES):
                continue
            files.append(Path(parent) / name)
    return files


def stage_tree(root: Path, relative: str, package_dir: Path) -> str:
    """Copy root/relative into the package, one checked file at a time.

    Only git-tracked files ship, so untracked or ignored local files (such as
    evidence left beside a sample project) cannot change or break a package.
    Without a git checkout, the whole working tree is copied as before.
    Returns the selection used, for the manifest.
    """
    source_dir = root / relative
    destination_dir = package_dir / relative
    if destination_dir.exists():
        shutil.rmtree(destination_dir)
    files = tracked_files(root, relative)
    selection = "git-tracked"
    if files is None:
        files = working_tree_files(source_dir)
        selection = "working-tree"
    destination_dir.mkdir(parents=True, exist_ok=True)
    for source in files:
        destination = destination_dir / source.relative_to(source_dir)
        check_destination_length(source, destination)
        destination.parent.mkdir(parents=True, exist_ok=True)
        shutil.copy2(source, destination)
    return selection


def reject_output_link(path: Path) -> None:
    try:
        info = path.lstat()
    except FileNotFoundError:
        return
    if stat.S_ISLNK(info.st_mode) or getattr(info, "st_file_attributes", 0) & getattr(stat, "FILE_ATTRIBUTE_REPARSE_POINT", 0):
        raise ValueError(f"Package output must not contain a link or reparse point: {path}")


def safe_package_dir(output_root: Path, package_name: str) -> Path:
    if Path(package_name).name != package_name or "\\" in package_name:
        raise ValueError(f"Package name must be a single path component: {package_name}")
    resolved_output = output_root.resolve()
    package_dir = resolved_output / package_name
    reject_output_link(package_dir)
    if resolved_output == package_dir or resolved_output not in package_dir.parents:
        raise ValueError(f"Package directory escapes output root: {package_dir}")
    # Inspect before replacing old generated contents, without following directory links.
    for parent, directories, files in os.walk(package_dir, followlinks=False):
        for name in directories + files:
            reject_output_link(Path(parent) / name)
    return package_dir


def relative_path(path: Path, root: Path) -> str:
    return path.relative_to(root).as_posix()


def sha256_file(path: Path) -> str:
    digest = hashlib.sha256()
    with path.open("rb") as handle:
        for chunk in iter(lambda: handle.read(1024 * 1024), b""):
            digest.update(chunk)
    return digest.hexdigest()


def root_license_files(root: Path) -> list[Path]:
    files: list[Path] = []
    for pattern in ("LICENSE*", "COPYING*", "NOTICE*"):
        files.extend(path for path in root.glob(pattern) if path.is_file())
    return sorted(set(files))


def staged_license_files(package_dir: Path) -> list[str]:
    license_dir = package_dir / "licenses"
    if not license_dir.exists():
        return []
    return sorted(relative_path(path, package_dir) for path in license_dir.rglob("*") if path.is_file())


def compiled_catalogs(root: Path, binary: Path, explicit_directory: Path | None) -> tuple[dict, list[Path]]:
    directory = (explicit_directory if explicit_directory is not None else binary.parent.parent / "i18n").resolve()
    expected = sorted(path.with_suffix(".qm").name for path in (root / "i18n").glob("slopstudio_*.ts"))
    available = [directory / name for name in expected if (directory / name).is_file()]
    missing = [name for name in expected if not (directory / name).is_file()]
    if explicit_directory is not None and (not directory.is_dir() or missing):
        raise ValueError(f"Compiled translation directory must contain every application catalog: {directory}; missing: {', '.join(missing)}")
    return {
        "status": "complete" if expected and not missing else "partial" if available else "unavailable",
        "sourceDirectory": str(directory),
        "required": explicit_directory is not None,
        "catalogs": [f"i18n/{path.name}" for path in available],
        "missingCatalogs": [f"i18n/{name}" for name in missing],
    }, available


def write_platform_readme(package_dir: Path, target_platform: str, target_architecture: str, binary_name: str) -> str:
    target = TARGETS[target_platform]
    readme = package_dir / "platform" / "README.txt"
    readme.parent.mkdir(parents=True, exist_ok=True)
    lines = [
        f"SlopStudio portable package target: {target['displayName']} ({target_architecture})",
        "",
        "Launch notes:",
    ]
    lines.extend(f"- {note}" for note in target["launcherNotes"])
    lines.extend(
        [
            "",
            "Clean-machine smoke checklist:",
            f"- Confirm the staged executable exists at bin/{binary_name}.",
            "- Run `slopstudio --cli --version`.",
            "- Run `slopstudio --cli package validate <fixture-or-sample-package> --json`.",
            "- Run `slopstudio --cli compiler profiles --json`.",
            "- Run `slopstudio --cli localization report --locale ar --json`.",
            "- Open the GUI, complete or skip first-run setup, and verify the Activity Center is visible.",
            "- Confirm docs/html/index.html, docs/OFFLINE_USER_GUIDE.md, i18n/slopstudio_en.ts, and licenses/THIRD_PARTY_LICENSES.md are present.",
            "- Check compiledLocalization in package-manifest.json; runtime translations require the listed .qm catalogs, not just .ts sources.",
        ]
    )
    readme.write_text("\n".join(lines) + "\n", encoding="utf-8")
    return relative_path(readme, package_dir)


def write_license_bundle(root: Path, package_dir: Path) -> tuple[str, list[str]]:
    license_dir = package_dir / "licenses"
    license_dir.mkdir(parents=True, exist_ok=True)

    copied_sources: list[str] = []
    for license_file in root_license_files(root):
        destination = license_dir / "slopstudio" / license_file.name
        copy_path(license_file, destination)
        copied_sources.append(relative_path(destination, package_dir))

    for relative in ("docs/CREDITS.md", "docs/DEPENDENCIES.md", "docs/PACKAGING.md"):
        source = root / relative
        if source.exists():
            destination = license_dir / relative
            copy_path(source, destination)
            copied_sources.append(relative_path(destination, package_dir))

    compiler_rows: list[str] = []
    for name, relative in COMPILER_LICENSE_SOURCES:
        source = root / relative
        if not source.exists():
            continue
        destination = license_dir / "external" / "compilers" / name / source.name
        copy_path(source, destination)
        copied_sources.append(relative_path(destination, package_dir))
        compiler_rows.append(f"| {name} | `{relative}` | `{relative_path(destination, package_dir)}` |")

    audio_rows: list[str] = []
    for name in ("LICENSE", "LICENSE-OOURA.txt", "SLOPSTUDIO.md", "UPSTREAM.json"):
        relative = f"external/audio/r8brain-free-src/{name}"
        destination = license_dir / relative
        copy_path(root / relative, destination)
        copied_sources.append(relative_path(destination, package_dir))
        audio_rows.append(f"- `{relative_path(destination, package_dir)}`")

    decoder_rows: list[str] = []
    for component in ("dr_libs", "libogg", "libvorbis"):
        for name in ("LICENSE" if component == "dr_libs" else "COPYING", "SLOPSTUDIO.md", "UPSTREAM.json"):
            relative = f"external/audio/{component}/{name}"
            destination = license_dir / relative
            copy_path(root / relative, destination)
            copied_sources.append(relative_path(destination, package_dir))
            decoder_rows.append(f"- `{relative_path(destination, package_dir)}`")

    meter_rows: list[str] = []
    for name in ("COPYING", "SLOPSTUDIO.md", "UPSTREAM.json", "doc/license/R128Scan.txt", "doc/license/queue.txt"):
        relative = f"external/audio/libebur128/{name}"
        destination = license_dir / relative
        copy_path(root / relative, destination)
        copied_sources.append(relative_path(destination, package_dir))
        meter_rows.append(f"- `{relative_path(destination, package_dir)}`")

    duplex_rows: list[str] = []
    for name in ("LICENSE.txt", "SLOPSTUDIO.md", "UPSTREAM.json"):
        relative = f"external/audio/portaudio/{name}"
        destination = license_dir / relative
        copy_path(root / relative, destination)
        copied_sources.append(relative_path(destination, package_dir))
        duplex_rows.append(f"- `{relative_path(destination, package_dir)}`")

    atlas_rows: list[str] = []
    for name in ("LICENSE", "LICENSE-THIRD-PARTY.txt", "SLOPSTUDIO.md", "UPSTREAM.json"):
        relative = f"external/modelling/xatlas/{name}"
        destination = license_dir / relative
        copy_path(root / relative, destination)
        copied_sources.append(relative_path(destination, package_dir))
        atlas_rows.append(f"- `{relative_path(destination, package_dir)}`")

    render_rows: list[str] = []
    for name in ("LICENSE.md", "LICENSES/Apache-2.0.txt", "LICENSES/MIT.txt", "SLOPSTUDIO.md", "UPSTREAM.json"):
        relative = f"external/graphics/vulkan-headers/{name}"
        destination = license_dir / relative
        copy_path(root / relative, destination)
        copied_sources.append(relative_path(destination, package_dir))
        render_rows.append(f"- `{relative_path(destination, package_dir)}`")

    third_party = license_dir / "THIRD_PARTY_LICENSES.md"
    third_party.write_text(
        "\n".join(
            [
                "# Third-Party Licenses",
                "",
                "This bundle keeps license and attribution files visible in portable SlopStudio packages.",
                "Compiler sources are not bundled as executable toolchains in this package unless a future release manifest says otherwise, but their imported source licenses remain copied for review.",
                "",
                "## SlopStudio",
                "",
                "- SlopStudio root license: `licenses/slopstudio/LICENSE`.",
                "- Credits: `licenses/docs/CREDITS.md`.",
                "- Dependency notes: `licenses/docs/DEPENDENCIES.md`.",
                "- Packaging notes: `licenses/docs/PACKAGING.md`.",
                "",
                "## Audio Sample Rate Conversion",
                "",
                "Sample rate converter designed by Aleksey Vaneev of Voxengo.",
                "r8brain-free-src 7.5 (MIT), including Takuya Ooura's permissively licensed FFT.",
                *audio_rows,
                "",
                "## Compressed Audio Decoding",
                "",
                "David Reid's dr_mp3/dr_flac (MIT-0), including public-domain minimp3 ancestry, and Xiph.Org's libogg/libvorbis (BSD-3-Clause).",
                *decoder_rows,
                "",
                "## Audio Loudness Metering",
                "",
                "Jan Kokemüller's libebur128 1.2.6 (MIT), including Chris Moeller's MIT R128Scan notice and a BSD-3-Clause internal queue.",
                *meter_rows,
                "",
                "PortAudio (MIT-style permissive), pinned WASAPI/CoreAudio/ALSA sources with reviewed private host patches.",
                "",
                *duplex_rows,
                "",
                "## Mesh UV Atlas Generation",
                "",
                "Jonathan Young's xatlas (MIT), with thekla_atlas/NVIDIA and Fast-BVH ancestry, and Bruno Levy's OpenNL (BSD-3-Clause).",
                *atlas_rows,
                "",
                "## 3D Rendering",
                "",
                "The Khronos Group's Vulkan-Headers v1.4.313 (Apache-2.0), compiled into the Vulkan renderer. The Vulkan loader and OpenGL drivers come from the system and are not bundled.",
                *render_rows,
                "",
                "## Imported Compiler Source Licenses",
                "",
                "| Component | Repository source | Bundled license file |",
                "| --- | --- | --- |",
                *compiler_rows,
                "",
            ]
        ),
        encoding="utf-8",
    )
    copied_sources.append(relative_path(third_party, package_dir))
    return relative_path(third_party, package_dir), sorted(set(copied_sources))


def write_checksums(package_dir: Path) -> str:
    checksum_path = package_dir / "CHECKSUMS.sha256"
    entries: list[str] = []
    for path in sorted(package_dir.rglob("*")):
        if not path.is_file() or path == checksum_path:
            continue
        entries.append(f"{sha256_file(path)}  {relative_path(path, package_dir)}")
    checksum_path.write_text("\n".join(entries) + "\n", encoding="utf-8")
    return relative_path(checksum_path, package_dir)


def build_manifest(
    root: Path,
    binary: Path,
    package_name: str,
    package_dir: Path,
    version: str,
    target_platform: str,
    target_architecture: str,
    included_samples: bool,
    archive_path: Path | None,
    platform_readme: str,
    license_bundle: str,
    license_files: list[str],
    checksums_path: str,
    compiled_localization: dict,
    html_documentation: bool = False,
    samples_selection: str = "",
) -> dict:
    included_docs = [relative for relative in CANONICAL_DOCS if (root / relative).exists()]
    localization_root = root / "i18n"
    included_localization_catalogs = (
        sorted(relative_path(path, root) for path in localization_root.glob("slopstudio_*.ts") if path.is_file())
        if localization_root.exists()
        else []
    )
    target = TARGETS[target_platform]
    return {
        "schemaVersion": 2,
        "packageName": package_name,
        "version": version,
        "createdUtc": datetime.now(timezone.utc).replace(microsecond=0).isoformat().replace("+00:00", "Z"),
        "targetPlatform": target_platform,
        "targetPlatformName": target["displayName"],
        "targetArchitecture": target_architecture,
        "hostPlatform": host_target(),
        "hostArchitecture": host_architecture(),
        "stagingDirectory": str(package_dir),
        "archivePath": str(archive_path) if archive_path else "",
        "binary": {
            "sourcePath": str(binary),
            "stagedPath": f"bin/{binary.name}",
            "sha256": sha256_file(binary),
        },
        "includedDocs": included_docs,
        "localizationCatalogRoot": "i18n" if localization_root.exists() else "",
        "includedLocalizationCatalogs": included_localization_catalogs,
        "compiledLocalization": compiled_localization,
        "offlineUserGuide": "docs/OFFLINE_USER_GUIDE.md" if (root / "docs/OFFLINE_USER_GUIDE.md").exists() else "",
        "htmlDocumentation": "docs/html/index.html" if html_documentation else "",
        "platformReadme": platform_readme,
        "includedSamples": included_samples,
        "samplesSelection": samples_selection,
        "licenseBundle": license_bundle,
        "licenseFiles": license_files,
        "checksums": checksums_path,
        "qtDeployment": {
            "status": "planned",
            "tool": target["deploymentTool"],
            "notes": "Run the listed Qt deployment tool for this target before publishing a production-ready portable artifact.",
        },
        "externalCompilersBundled": False,
        "externalCompilerNotes": "Imported compiler source licenses are bundled for review; compiler executables remain external until a release explicitly stages them.",
    }


def validate_docs_site(docs_site: Path) -> None:
    if not docs_site.is_dir():
        raise FileNotFoundError(f"HTML documentation directory does not exist: {docs_site}")
    missing = [relative for relative in HTML_DOCS_REQUIRED_FILES if not (docs_site / relative).is_file()]
    if missing:
        raise FileNotFoundError(
            f"HTML documentation in {docs_site} is incomplete; missing: {', '.join(missing)}"
        )


def build_html_docs(version: str, destination: Path) -> Path:
    scripts_dir = str(Path(__file__).resolve().parent)
    if scripts_dir not in sys.path:
        sys.path.insert(0, scripts_dir)
    import build_docs_site  # local sibling script

    if build_docs_site.MISSING_TOOLS is not None:
        raise RuntimeError(
            "HTML documentation is required for packages, but Markdown/Pygments are not installed. "
            "Pass --docs-site <dir> or install scripts/requirements-docs.txt."
        )
    ref = "main" if "+" in version else f"v{version}"
    errors = build_docs_site.build(destination, version, ref)
    if errors:
        raise ValueError("HTML documentation build failed: " + "; ".join(errors))
    validate_docs_site(destination)
    return destination


def create_package(
    binary: Path,
    output_root: Path,
    version: str,
    include_samples: bool,
    archive: bool,
    target_platform: str,
    target_architecture: str,
    compiled_translations: Path | None = None,
    source_root: Path | None = None,
    *,
    docs_site: Path | None = None,
    include_html_docs: bool | None = None,
) -> tuple[Path, Path | None]:
    root = source_root if source_root is not None else repo_root()
    binary = binary.resolve()
    if not binary.exists():
        raise FileNotFoundError(f"Binary not found: {binary}")
    if target_platform not in TARGETS:
        raise ValueError(f"Unsupported target platform: {target_platform}")

    compiled_localization, catalogs = compiled_catalogs(root, binary, compiled_translations)

    package_name = f"slopstudio-{version}-{TARGETS[target_platform]['archiveName']}-{target_architecture}"
    package_dir = safe_package_dir(output_root, package_name)
    archive_path = package_dir.parent / f"{package_dir.name}.zip" if archive else None
    if archive_path is not None:
        reject_output_link(archive_path)
    protected_inputs = [binary, *catalogs]
    if docs_site is not None:
        protected_inputs.append(docs_site)
    for source in protected_inputs:
        if source.resolve().is_relative_to(package_dir):
            raise ValueError(f"Package output would replace a required input: {source}")

    generated_docs_dir: tempfile.TemporaryDirectory[str] | None = None
    resolved_docs_site: Path | None = None
    try:
        if docs_site is not None:
            resolved_docs_site = docs_site.resolve()
            validate_docs_site(resolved_docs_site)
        elif include_html_docs is True:
            generated_docs_dir = tempfile.TemporaryDirectory(prefix="slopstudio-html-docs-")
            resolved_docs_site = build_html_docs(version, Path(generated_docs_dir.name) / "docs-site")
        elif include_html_docs is None and (root / "docs" / "manual" / "manual.json").is_file() and root.resolve() == repo_root().resolve():
            generated_docs_dir = tempfile.TemporaryDirectory(prefix="slopstudio-html-docs-")
            resolved_docs_site = build_html_docs(version, Path(generated_docs_dir.name) / "docs-site")

        if package_dir.exists():
            shutil.rmtree(package_dir)
        package_dir.mkdir(parents=True)

        copy_path(binary, package_dir / "bin" / binary.name)
        for relative in ("README.md", "VERSION", "CHANGELOG.md"):
            if (root / relative).exists():
                copy_path(root / relative, package_dir / relative)
        copy_path(root / "docs", package_dir / "docs")
        if resolved_docs_site is not None:
            # The rendered manual (scripts/build_docs_site.py), opened from docs/html/index.html.
            copy_path(resolved_docs_site, package_dir / "docs" / "html")
    finally:
        if generated_docs_dir is not None:
            generated_docs_dir.cleanup()

    if (root / "i18n").exists():
        shutil.copytree(root / "i18n", package_dir / "i18n",
                        ignore=shutil.ignore_patterns("__pycache__", "*.pyc", "*.qm"))
    for catalog in catalogs:
        copy_path(catalog, package_dir / "i18n" / catalog.name)
    samples_selection = stage_tree(root, "samples", package_dir) if include_samples else ""

    platform_readme = write_platform_readme(package_dir, target_platform, target_architecture, binary.name)
    license_bundle, license_files = write_license_bundle(root, package_dir)

    manifest_path = package_dir / "package-manifest.json"
    manifest_path.write_text(
        json.dumps(
            build_manifest(
                root,
                binary,
                package_name,
                package_dir,
                version,
                target_platform,
                target_architecture,
                include_samples,
                archive_path,
                platform_readme,
                license_bundle,
                license_files,
                "CHECKSUMS.sha256",
                compiled_localization,
                html_documentation=resolved_docs_site is not None,
                samples_selection=samples_selection,
            ),
            indent=2,
        )
        + "\n",
        encoding="utf-8",
    )
    write_checksums(package_dir)

    if archive:
        archive_base = package_dir.parent / package_dir.name
        archive_file = shutil.make_archive(str(archive_base), "zip", package_dir.parent, package_dir.name)
        archive_path = Path(archive_file)
    return package_dir, archive_path


def requested_targets(target_platform: str) -> list[str]:
    if target_platform == "current":
        return [host_target()]
    if target_platform == "all":
        return list(TARGETS)
    return [target_platform]


def main() -> int:
    root = repo_root()
    parser = argparse.ArgumentParser(description="Stage portable SlopStudio package artifacts.")
    parser.add_argument("--binary", required=True, help="Built slopstudio executable to stage.")
    parser.add_argument("--output", default=str(root / "dist"), help="Output directory for staged packages.")
    parser.add_argument("--version", default=read_version(root), help="Package version. Defaults to VERSION.")
    parser.add_argument("--no-samples", action="store_true", help="Do not include sample projects.")
    parser.add_argument("--archive", action="store_true", help="Create zip archives next to staged directories.")
    parser.add_argument("--target-platform", choices=["current", "all", *TARGETS.keys()], default="current", help="Portable target platform to stage.")
    parser.add_argument("--target-architecture", default=host_architecture(), help="Target architecture label for the package name and manifest.")
    parser.add_argument("--compiled-translations", type=Path, help="Require and copy all application .qm catalogs from this directory. By default, discover available catalogs beside the Meson binary at ../i18n.")
    parser.add_argument("--docs-site", type=Path, help="Rendered HTML documentation (scripts/build_docs_site.py) to include as docs/html. Built automatically when omitted.")
    parser.add_argument("--no-html-docs", action="store_true", help="Omit the HTML documentation (development-only; release packages always bundle docs/html).")
    args = parser.parse_args()

    try:
        packages = [
            create_package(
                Path(args.binary),
                Path(args.output),
                args.version,
                include_samples=not args.no_samples,
                archive=args.archive,
                target_platform=target,
                target_architecture=args.target_architecture,
                compiled_translations=args.compiled_translations,
                docs_site=args.docs_site,
                include_html_docs=not args.no_html_docs,
            )
            for target in requested_targets(args.target_platform)
        ]
    except Exception as exc:  # noqa: BLE001 - command-line tool reports concise failure.
        print(f"Packaging failed: {exc}", file=sys.stderr)
        return 1

    for package_dir, archive_path in packages:
        print(f"Portable package staged: {package_dir}")
        if archive_path:
            print(f"Portable package archive: {archive_path}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
