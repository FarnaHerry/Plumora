"""Check version metadata before packaging and stage versioned release assets."""
import argparse
import plistlib
import re
from pathlib import Path


def read(path):
    return Path(path).read_text(encoding="utf-8")


def check(tag):
    version = re.search(r"project\(Plumora VERSION (\d+\.\d+\.\d+) ", read("CMakeLists.txt"))[1]
    if tag and tag != f"v{version}":
        raise SystemExit(f"Tag {tag} does not match CMake v{version}")
    android = read("platform/android/build.gradle")
    ios = plistlib.loads(Path("platform/ios/Info.plist").read_bytes())
    if (re.search(r"versionName '([^']+)'", android)[1] != version
            or ios["CFBundleShortVersionString"] != version):
        raise SystemExit(f"Android and iOS must both use {version}")
    code = re.search(r"versionCode (\d+)", android)[1]
    if int(code) < 1 or ios["CFBundleVersion"] != code:
        raise SystemExit("Android and iOS build numbers must agree")
    sections = re.split(r"^## (v\d+\.\d+\.\d+)$", read("CHANGELOG.md"), flags=re.M)
    if len(sections) < 3 or sections[1] != f"v{version}" or not sections[2].strip():
        raise SystemExit(f"Expected release notes for v{version} at the top of CHANGELOG.md")
    print(f"Plumora v{version} (build {code})")
    return sections[2].strip()


def stage(tag, notes):
    directory = Path("packages")
    binaries = ["windows-x64-Setup.exe", "windows-x64.zip",
                "linux-x64.tar.gz", "android-arm64-debug.APK"]
    version = tag[1:]
    packages = [f"plumora_{version}-1_amd64.deb", f"plumora-{version}-1.x86_64.rpm"]
    expected = set(packages + ["Plumora-" + name for name in binaries])
    if {p.name for p in directory.iterdir()} != expected or any(
            not (directory / name).is_file() or not (directory / name).stat().st_size for name in expected):
        raise SystemExit(f"Expected exactly six non-empty release assets: {sorted(expected)}")
    for name in binaries:
        (directory / f"Plumora-{name}").rename(directory / f"Plumora-{tag}-{name}")
    sums = f"Plumora-{tag}-SHA256SUMS"
    Path("release-notes.md").write_text(f"""## Plumora {tag}

{notes}

### 安装与校验 / Install and verify

[APT / DNF](https://farnaherry.github.io/Plumora/#install) · [OpenPGP](https://farnaherry.github.io/Plumora/apt/plumora.asc)

```sh
gpg --show-keys --fingerprint plumora.asc
# 8FE0 D0E7 66B4 FBEA FDF4 F592 3674 1EFF 9A01 66DC
gpg --import plumora.asc
gpg --verify {sums}.asc {sums}
sha256sum --check --ignore-missing {sums}
```
""", encoding="utf-8")


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("action", choices=["check", "stage"])
    parser.add_argument("tag", nargs="?")
    args = parser.parse_args()
    if args.action == "stage" and not args.tag:
        parser.error("stage requires a version tag")
    notes = check(args.tag)
    if args.action == "stage":
        stage(args.tag, notes)
