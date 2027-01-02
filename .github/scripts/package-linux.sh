#!/usr/bin/env bash
# Build both distributions from the same staged, tested Linux installation.
set -euo pipefail
source .github/scripts/repository-config.sh
version=${1#v}
[[ $version =~ ^[0-9]+\.[0-9]+\.[0-9]+$ ]] || exit 2
work=$(mktemp -d)
trap 'rm -rf -- "$work"' EXIT
out=$PWD/packages
archive="$out/Plumora-$version-linux-x86_64"
root=$work/root
mkdir -p "$out" "$root/usr/lib/plumora" "$root/usr/share/doc/plumora" "$root/usr/bin"
tar -xzf "$archive.tar.gz" -C "$work"
cp -a "$work/bin/." "$root/usr/lib/plumora/"
cp -a "$work/share" "$root/usr/"
cp -a "$work/licenses/." "$root/usr/share/doc/plumora/"
cp "$work/licenses/LICENSE" "$root/usr/share/doc/plumora/copyright"
ln -s ../lib/plumora/Plumora "$root/usr/bin/plumora"
sed -i 's|^Exec=Plumora |Exec=/usr/lib/plumora/Plumora |' "$root/usr/share/applications/dev.farna.Plumora.desktop"
test -x "$root/usr/bin/plumora"
desktop-file-validate "$root/usr/share/applications/dev.farna.Plumora.desktop"

# A local installation must work offline, without nesting APT/DNF transactions.
mkdir -m700 "$work/gpg"
fingerprint=$(gpg --homedir "$work/gpg" --batch --show-keys --with-colons platform/linux/plumora.asc |
  awk -F: '$1=="pub"{p=1} $1=="fpr"&&p{print $10;p=0}')
[[ $fingerprint == 8FE0D0E766B4FBEAFDF4F59236741EFF9A0166DC ]] || { echo 'Unexpected Plumora key' >&2; exit 1; }
mkdir -p "$root/DEBIAN" "$root/etc/plumora" "$work/rpm/etc/yum.repos.d"
apt_source > "$root/etc/plumora/plumora.sources"
echo /etc/plumora/plumora.sources > "$root/DEBIAN/conffiles"
install -m755 platform/linux/debian/{postinst,postrm} "$root/DEBIAN/"
install -Dm644 platform/linux/plumora.asc "$work/rpm/etc/pki/rpm-gpg/PLUMORA"
dnf_source file:///etc/pki/rpm-gpg/PLUMORA > "$work/rpm/etc/yum.repos.d/plumora.repo"
cd "$work"
mkdir -p debian
touch debian/control
deps=$(dpkg-shlibdeps -O -e"$root/usr/lib/plumora/Plumora" | sed -n 's/^shlibs:Depends=//p')
test -n "$deps"
cat > "$root/DEBIAN/control" <<EOF
Package: plumora
Version: $version-1
Architecture: amd64
Maintainer: FarnaHerry <108510510+FarnaHerry@users.noreply.github.com>
Homepage: https://github.com/FarnaHerry/Plumora
Section: editors
Priority: optional
Replaces: pluma-ink (<= 0.1.0-1)
Conflicts: pluma-ink (<= 0.1.0-1)
Depends: $deps, libgtk-4-1 (>= 4.14)
Description: Plumora, a tabbed UTF-8 text editor
 Configures the signed Plumora APT repository for future updates.
EOF
dpkg-deb --root-owner-group --build "$root" "$archive.deb"
cat > plumora.spec <<EOF
Name: plumora
Version: $version
Release: 1
Summary: Plumora, a tabbed UTF-8 text editor
License: MIT AND LicenseRef-Lib-CodeEditor
URL: https://github.com/FarnaHerry/Plumora
Requires: gtk4 >= 4.14
Obsoletes: pluma-ink <= 0.1.0-1
%global debug_package %{nil}
%description
A desktop plain-text editor built with HuxerUI and Ink.
Includes the signed Plumora DNF repository and its public key for future updates.
%install
mkdir -p %{buildroot}
cp -a "$root/usr" "$work/rpm/etc" %{buildroot}/
%files
%config(noreplace) /etc/yum.repos.d/plumora.repo
%config(noreplace) /etc/pki/rpm-gpg/PLUMORA
/usr/bin/plumora
/usr/lib/plumora
/usr/share/doc/plumora
/usr/share/applications/dev.farna.Plumora.desktop
/usr/share/icons/hicolor/*/apps/dev.farna.Plumora.*
EOF
rpmbuild --define "_topdir $work/rpmbuild" -bb plumora.spec
cp "$work/rpmbuild/RPMS/x86_64/plumora-$version-1.x86_64.rpm" "$archive.rpm"
