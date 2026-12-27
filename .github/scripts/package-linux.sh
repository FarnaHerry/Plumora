#!/usr/bin/env bash
# Build both distributions from the same staged, tested Linux installation.
set -euo pipefail
version=${1#v}
[[ $version =~ ^[0-9]+\.[0-9]+\.[0-9]+$ ]] || exit 2
work=$(mktemp -d)
out=$PWD/packages
root=$work/root
mkdir -p "$out" "$root/usr/lib/plumora" "$root/usr/share/doc/plumora" "$root/usr/bin"
tar -xzf "$out/Plumora-linux-x64.tar.gz" -C "$work"
cp -a "$work/bin/." "$root/usr/lib/plumora/"
cp -a "$work/share" "$root/usr/"
cp -a "$work/licenses/." "$root/usr/share/doc/plumora/"
cp "$work/licenses/LICENSE" "$root/usr/share/doc/plumora/copyright"
ln -s ../lib/plumora/Plumora "$root/usr/bin/plumora"
sed -i 's|^Exec=Plumora |Exec=/usr/lib/plumora/Plumora |' "$root/usr/share/applications/dev.farna.Plumora.desktop"
test -x "$root/usr/bin/plumora"
desktop-file-validate "$root/usr/share/applications/dev.farna.Plumora.desktop"
cd "$work"
mkdir -p debian
touch debian/control
deps=$(dpkg-shlibdeps -O -e"$root/usr/lib/plumora/Plumora" | sed -n 's/^shlibs:Depends=//p')
test -n "$deps"
mkdir "$root/DEBIAN"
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
EOF
dpkg-deb --root-owner-group --build "$root" "$out/plumora_${version}-1_x86_64.deb"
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
%install
mkdir -p %{buildroot}
cp -a "$root/usr" %{buildroot}/
%files
/usr/bin/plumora
/usr/lib/plumora
/usr/share/doc/plumora
/usr/share/applications/dev.farna.Plumora.desktop
/usr/share/icons/hicolor/*/apps/dev.farna.Plumora.*
EOF
rpmbuild --define "_topdir $work/rpmbuild" -bb plumora.spec
cp "$work/rpmbuild/RPMS/x86_64/plumora-$version-1.x86_64.rpm" "$out/"
