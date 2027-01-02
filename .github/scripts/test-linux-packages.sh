#!/usr/bin/env bash
# Exercise the actual payloads in temporary roots, never the runner's repositories.
set -euo pipefail
work=$(mktemp -d)
trap 'rm -rf -- "$work"' EXIT
deb=$work/deb
rpmroot=$work/rpm
archive="packages/${PLUMORA_LINUX:?}"
test "$(dpkg-deb -f "$archive.deb" Architecture)" = amd64
test "$(rpm -qp --qf '%{ARCH}' "$archive.rpm")" = x86_64
dpkg-deb --raw-extract "$archive.deb" "$deb"
parts=$deb/etc/apt/sources.list.d
source_file=$parts/plumora.sources
configure() { DPKG_ROOT="$deb" "$deb/DEBIAN/postinst" configure; }
remove() { DPKG_ROOT="$deb" "$deb/DEBIAN/postrm" remove; }
configure
configure
test -L "$source_file"
grep -Fxq /etc/plumora/plumora.sources "$deb/DEBIAN/conffiles"
sed -n '/^Signed-By:$/,$ { /^ / { s/^ //; s/^\.$//; p; }; }' "$source_file" | cmp - platform/linux/plumora.asc
mkdir -p "$work/lists/partial"
apt-get -o Dir::Etc::sourcelist=/dev/null -o Dir::Etc::sourceparts="$parts" \
  -o Dir::State::lists="$work/lists" -o Debug::NoLocking=true --print-uris update |
  grep -F 'https://farnaherry.github.io/Plumora/apt/dists/stable/InRelease'
remove
test ! -L "$source_file"

# The curl installer uses a .list, and the manual download is a .sources file.
for path in "$parts/plumora.list" "$source_file" "$parts/other.list"; do
  echo 'deb https://farnaherry.github.io/Plumora/apt/ stable main' > "$path"
  configure
  test ! -L "$source_file"
  remove
  grep -Fxq 'deb https://farnaherry.github.io/Plumora/apt/ stable main' "$path"
  rm "$path"
done

mkdir "$rpmroot"
rpm2cpio "$archive.rpm" | (cd "$rpmroot" && cpio --quiet -id --no-absolute-filenames)
cmp platform/linux/plumora.asc "$rpmroot/etc/pki/rpm-gpg/PLUMORA"
repo=$rpmroot/etc/yum.repos.d/plumora.repo
for line in '[plumora]' 'baseurl=https://farnaherry.github.io/Plumora/rpm/x86_64/' \
    enabled=1 gpgcheck=1 repo_gpgcheck=1 gpgkey=file:///etc/pki/rpm-gpg/PLUMORA; do
  grep -Fxq "$line" "$repo"
done
rpm -qp --qf '[%{FILENAMES} %{FILEFLAGS:fflags}\n]' "$archive.rpm" > "$work/flags"
for path in /etc/yum.repos.d/plumora.repo /etc/pki/rpm-gpg/PLUMORA; do
  grep -F "$path " "$work/flags" | grep -E ' (c.*n|n.*c)'
done
test ! -e "$rpmroot/etc/apt" && test ! -e "$rpmroot/etc/plumora" && test ! -e "$deb/etc/yum.repos.d"
