"""Check version metadata before packaging and stage versioned release assets."""
import argparse
import os
import plistlib
import re
from pathlib import Path


def read(path):
    return Path(path).read_text(encoding="utf-8")


def names(version):
    prefix = f"Plumora-{version}"
    return {
        "windows": f"{prefix}-windows-x86_64",
        "linux": f"{prefix}-linux-x86_64",
        "android": f"{prefix}-android-arm64",
        "macos": f"{prefix}-macos-arm64",
        "ios": f"{prefix}-ios-arm64-simulator",
        "sums": f"{prefix}-SHA256SUMS",
    }


def repository_assets(tag):
    """Return the published DEB, RPM, checksum and installer names for Pages."""
    if not re.fullmatch(r"v[0-9]+\.[0-9]+\.[0-9]+", tag):
        raise SystemExit(f"Invalid release tag: {tag}")
    version = tag[1:]
    if tuple(map(int, version.split("."))) <= (0, 1, 14):
        # Published releases and their signed checksum lists are immutable.
        package = "pluma-ink" if tag == "v0.1.0" else "plumora"
        if tag in ("v0.1.0", "v0.1.1", "v0.1.2"):
            sums = "SHA256SUMS"
            setup = "" if tag == "v0.1.0" else "Plumora-windows-x64-Setup.exe"
        else:
            sums = f"Plumora-{tag}-SHA256SUMS"
            setup = f"Plumora-{tag}-windows-x64-Setup.exe"
        return f"{package}_{version}-1_amd64.deb", f"{package}-{version}-1.x86_64.rpm", sums, setup
    base = names(version)
    return (base["linux"] + ".deb", base["linux"] + ".rpm", base["sums"], base["windows"] + ".exe")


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
    return version, sections[2].strip()


def stage(version, notes):
    directory = Path("packages")
    base = names(version)
    expected = {
        base["windows"] + ".exe", base["windows"] + ".zip",
        base["linux"] + ".tar.gz", base["linux"] + ".deb", base["linux"] + ".rpm",
        base["android"] + ".apk",
    }
    if {p.name for p in directory.iterdir()} != expected or any(
            not (directory / name).is_file() or not (directory / name).stat().st_size for name in expected):
        raise SystemExit(f"Expected exactly six non-empty release assets: {sorted(expected)}")
    sums = base["sums"]
    Path("release-notes.md").write_text(f"""## Plumora v{version}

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
    parser.add_argument("action", choices=["check", "stage", "repository"])
    parser.add_argument("tag", nargs="?")
    parser.add_argument("--github-env", action="store_true", help="Export artifact names for later workflow steps")
    args = parser.parse_args()
    if args.action != "check" and not args.tag:
        parser.error(f"{args.action} requires a version tag")
    if args.action == "repository":
        print(*repository_assets(args.tag))
        raise SystemExit
    version, notes = check(args.tag)
    if args.action == "stage":
        stage(version, notes)
    if args.github_env:
        with open(os.environ["GITHUB_ENV"], "a", encoding="utf-8") as env:
            print(f"PLUMORA_VERSION={version}", file=env)
            for key, value in names(version).items():
                print(f"PLUMORA_{key.upper()}={value}", file=env)
