#!/usr/bin/env bash
# Build both distributions from the same staged, tested Linux installation.
set -euo pipefail
version=${1#v}
[[ $version =~ ^[0-9]+\.[0-9]+\.[0-9]+$ ]] || exit 2
work=$(mktemp -d)
out=$PWD/packages
root=$work/root
mkdir -p "$out" "$root/usr/lib/pluma-ink" "$root/usr/share/doc/pluma-ink" "$root/usr/bin"
tar -xzf "$out/Pluma-linux-x64.tar.gz" -C "$work"
cp -a "$work/bin/." "$root/usr/lib/pluma-ink/"
cp -a "$work/share" "$root/usr/"
cp -a "$work/licenses/." "$root/usr/share/doc/pluma-ink/"
cp "$work/licenses/LICENSE" "$root/usr/share/doc/pluma-ink/copyright"
ln -s ../lib/pluma-ink/Pluma "$root/usr/bin/pluma-ink"
sed -i 's|^Exec=Pluma |Exec=/usr/lib/pluma-ink/Pluma |' "$root/usr/share/applications/dev.farna.Pluma.desktop"
test -x "$root/usr/bin/pluma-ink"
desktop-file-validate "$root/usr/share/applications/dev.farna.Pluma.desktop"
cd "$work"
mkdir -p debian
touch debian/control
deps=$(dpkg-shlibdeps -O -e"$root/usr/lib/pluma-ink/Pluma" | sed -n 's/^shlibs:Depends=//p')
test -n "$deps"
mkdir "$root/DEBIAN"
cat > "$root/DEBIAN/control" <<EOF
Package: pluma-ink
Version: $version-1
Architecture: amd64
Maintainer: FarnaHerry <108510510+FarnaHerry@users.noreply.github.com>
Homepage: https://github.com/FarnaHerry/Pluma
Section: editors
Priority: optional
Depends: $deps, libgtk-4-1 (>= 4.14)
Description: Pluma, a tabbed UTF-8 text editor with the Ink theme
EOF
dpkg-deb --root-owner-group --build "$root" "$out/pluma-ink_${version}-1_amd64.deb"
cat > pluma.spec <<EOF
Name: pluma-ink
Version: $version
Release: 1
Summary: Pluma, a tabbed UTF-8 text editor with the Ink theme
License: MIT AND LicenseRef-Lib-CodeEditor
URL: https://github.com/FarnaHerry/Pluma
Requires: gtk4 >= 4.14
%global debug_package %{nil}
%description
A desktop plain-text editor built with HuxerUI and Ink.
%install
mkdir -p %{buildroot}
cp -a "$root/usr" %{buildroot}/
%files
/usr/bin/pluma-ink
/usr/lib/pluma-ink
/usr/share/doc/pluma-ink
/usr/share/applications/dev.farna.Pluma.desktop
/usr/share/icons/hicolor/*/apps/dev.farna.Pluma.*
EOF
rpmbuild --define "_topdir $work/rpmbuild" -bb pluma.spec
cp "$work/rpmbuild/RPMS/x86_64/pluma-ink-$version-1.x86_64.rpm" "$out/"
