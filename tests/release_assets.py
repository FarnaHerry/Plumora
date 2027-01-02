"""Exercise the same filename contract as Release and Pages, without signing or uploading."""
import os
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path


SCRIPT = Path(__file__).resolve().parents[1] / ".github/scripts/release.py"


class ReleaseAssets(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name)
        self.env_file = self.root / "actions.env"

    def invoke(self, *args, success=True):
        result = subprocess.run(
            [sys.executable, str(SCRIPT), *args], cwd=self.root, capture_output=True, text=True,
            env={**os.environ, "GITHUB_ENV": str(self.env_file)},
        )
        self.assertEqual(result.returncode == 0, success, result.stderr)
        return result.stdout.strip()

    def test_existing_repositories(self):
        self.assertEqual(self.invoke("repository", "v0.1.0").split(), [
            "pluma-ink_0.1.0-1_amd64.deb", "pluma-ink-0.1.0-1.x86_64.rpm", "SHA256SUMS"])
        self.assertEqual(self.invoke("repository", "v0.1.2").split()[-2:],
                         ["SHA256SUMS", "Plumora-windows-x64-Setup.exe"])
        self.assertEqual(self.invoke("repository", "v0.1.14").split(), [
            "plumora_0.1.14-1_amd64.deb", "plumora-0.1.14-1.x86_64.rpm",
            "Plumora-v0.1.14-SHA256SUMS", "Plumora-v0.1.14-windows-x64-Setup.exe"])
        self.invoke("repository", "0.1.15", success=False)

    def test_release_and_pages_agree(self):
        # Use the first version after the rename, independently of the current checkout.
        (self.root / "CMakeLists.txt").write_text("project(Plumora VERSION 0.1.15 LANGUAGES CXX)")
        (self.root / "CHANGELOG.md").write_text("## v0.1.15\nNotes")
        (self.root / "platform/android").mkdir(parents=True)
        (self.root / "platform/android/build.gradle").write_text("versionName '0.1.15'\nversionCode 16")
        (self.root / "platform/ios").mkdir()
        (self.root / "platform/ios/Info.plist").write_text(
            '<plist version="1.0"><dict><key>CFBundleShortVersionString</key><string>0.1.15</string>'
            '<key>CFBundleVersion</key><string>16</string></dict></plist>')
        self.invoke("check", "v0.1.15", "--github-env")
        env = dict(line.split("=", 1) for line in self.env_file.read_text().splitlines())
        self.assertEqual(env["PLUMORA_MACOS"], "Plumora-0.1.15-macos-arm64")
        self.assertEqual(env["PLUMORA_IOS"], "Plumora-0.1.15-ios-arm64-simulator")
        packages = self.root / "packages"
        packages.mkdir()
        for platform, ext in (("WINDOWS", "exe"), ("WINDOWS", "zip"), ("ANDROID", "apk"),
                              ("LINUX", "tar.gz"), ("LINUX", "deb"), ("LINUX", "rpm")):
            (packages / f"{env['PLUMORA_' + platform]}.{ext}").write_bytes(b"fixture")
        self.invoke("stage", "v0.1.15")
        self.assertEqual({p.name for p in packages.iterdir()}, {
            "Plumora-0.1.15-windows-x86_64.exe", "Plumora-0.1.15-windows-x86_64.zip",
            "Plumora-0.1.15-linux-x86_64.tar.gz", "Plumora-0.1.15-linux-x86_64.deb",
            "Plumora-0.1.15-linux-x86_64.rpm", "Plumora-0.1.15-android-arm64.apk"})
        deb, rpm, sums, setup = self.invoke("repository", "v0.1.15").split()
        for asset in deb, rpm, setup:
            self.assertTrue((packages / asset).is_file())
        self.assertEqual(sums, env["PLUMORA_SUMS"])
        self.assertEqual(sums, "SHA256SUMS")
        notes = (self.root / "release-notes.md").read_text(encoding="utf-8")
        self.assertIn("## Plumora v0.1.15", notes)
        self.assertIn("gpg --verify SHA256SUMS.asc SHA256SUMS", notes)
        self.assertIn("sha256sum --check --ignore-missing SHA256SUMS", notes)
        self.invoke("stage", "0.1.15", success=False)
        (packages / setup).rename(packages / "Plumora-v0.1.15-windows-x64-Setup.exe")
        self.invoke("stage", "v0.1.15", success=False)


if __name__ == "__main__":
    unittest.main()
