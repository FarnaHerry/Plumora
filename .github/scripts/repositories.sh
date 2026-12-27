#!/usr/bin/env bash
# Reconstruct the public indexes from stable signed releases. Never execute their payloads.
source .github/scripts/signing.sh
base=https://farnaherry.github.io/Plumora
site=$PWD/docs/dist
apt=$site/apt
rpmroot=$site/rpm/x86_64
pool=pool/main/p/plumora
suite=dists/stable
index=$suite/main/binary-amd64
mkdir -p "$apt/$pool" "$apt/$index" "$rpmroot"
cp platform/linux/plumora.asc "$apt/"
cp platform/linux/plumora.asc "$site/rpm/"
rpm --dbpath "$GNUPGHOME/rpmdb" --import platform/linux/plumora.asc
work=$(mktemp -d)
latest=$(gh release view --json tagName --jq .tagName)
[[ $latest =~ ^v[0-9]+\.[0-9]+\.[0-9]+$ ]]
gh api --paginate "repos/$GH_REPO/releases?per_page=100" \
  --jq '.[] | select(.draft==false and .prerelease==false) | .tag_name' > "$work/tags"
while IFS= read -r tag; do
  [[ $tag =~ ^v[0-9]+\.[0-9]+\.[0-9]+$ ]] || continue
  v=${tag#v}
  # The original signed v0.1.0 assets predate the rename.
  name=plumora
  if [[ $tag == v0.1.0 ]]; then name=pluma-ink; fi
  # Only the asset suffix changed. The Debian architecture remains amd64.
  deb_arch=x86_64
  if dpkg --compare-versions "$v" lt 0.1.7; then deb_arch=amd64; fi
  deb=${name}_${v}-1_${deb_arch}.deb
  pkg=$name-$v-1.x86_64.rpm
  sums="Plumora-$tag-SHA256SUMS"
  case "$tag" in v0.1.0|v0.1.1|v0.1.2) sums=SHA256SUMS ;; esac
  gh release download "$tag" -D "$work/$tag" -p "$deb" -p "$pkg" -p "$sums" -p "$sums.asc"
  (
    cd "$work/$tag"
    gpg --batch --verify "$sums.asc" "$sums"
    if [[ $tag == "$latest" ]]; then
      setup="Plumora-$tag-windows-x64-Setup.exe"
      gh release download "$tag" -p "$setup"
      hash=$(sha256sum "$setup" | cut -d' ' -f1)
      grep -Fx "$hash  $setup" "$sums"
      printf '%s\n' "$v" "$hash" "$(stat -c%s "$setup")" > "$RUNNER_TEMP/plumora-setup.txt"
    fi
    sha256sum "$deb" "$pkg" | while read -r hash file; do
      grep -Fx "$hash  $file" "$sums"
    done
    test "$(dpkg-deb -f "$deb" Package)" = "$name"
    test "$(dpkg-deb -f "$deb" Version)" = "$v-1"
    test "$(dpkg-deb -f "$deb" Architecture)" = amd64
    test "$(rpm -qp --nosignature --qf '%{NAME}-%{VERSION}-%{RELEASE}.%{ARCH}.rpm' "$pkg")" = "$pkg"
    rpm --dbpath "$GNUPGHOME/rpmdb" -Kv "$pkg" | grep -i 'signature.*: OK'
    cp "$deb" "$apt/$pool/"
    cp "$pkg" "$rpmroot/"
  )
done < "$work/tags"
(
  cd "$apt"
  apt-ftparchive packages pool > "$index/Packages"
  gzip -9nc "$index/Packages" > "$index/Packages.gz"
  apt-ftparchive -o APT::FTPArchive::Release::Origin=Plumora \
    -o APT::FTPArchive::Release::Label=Plumora \
    -o APT::FTPArchive::Release::Suite=stable \
    -o APT::FTPArchive::Release::Codename=stable \
    -o APT::FTPArchive::Release::Architectures=amd64 \
    -o APT::FTPArchive::Release::Components=main release "$suite" > "$work/Release"
  cp "$work/Release" "$suite/Release"
  sign --clearsign -o "$suite/InRelease" "$suite/Release"
  sign --detach-sign -o "$suite/Release.gpg" "$suite/Release"
  gpg --verify "$suite/InRelease"
)
createrepo_c "$rpmroot"
sign --detach-sign "$rpmroot/repodata/repomd.xml"
gpg --verify "$rpmroot/repodata/repomd.xml.asc" "$rpmroot/repodata/repomd.xml"
# APT 2.4+ supports an inline armored key scoped to this one repository.
{
  printf 'Types: deb\nURIs: %s/apt/\nSuites: stable\nComponents: main\nArchitectures: amd64\nSigned-By:\n' "$base"
  sed -e 's/^$/./' -e 's/^/ /' platform/linux/plumora.asc
} > "$apt/plumora.sources"
cat > "$site/rpm/plumora.repo" <<EOF
[plumora]
name=Plumora
baseurl=$base/rpm/x86_64/
enabled=1
gpgcheck=1
repo_gpgcheck=1
gpgkey=$base/rpm/plumora.asc
EOF
# Test the published source format against isolated APT state.
mkdir -p "$work/lists/partial"
sed "s|$base/apt/|file:$apt/|" "$apt/plumora.sources" > "$work/plumora.sources"
opts=(-o Dir::Etc::sourcelist="$work/plumora.sources" -o Dir::Etc::sourceparts=- -o Dir::State::lists="$work/lists" -o Debug::NoLocking=true -o Dir::Cache::pkgcache="" -o Dir::Cache::srcpkgcache="")
apt-get "${opts[@]}" update
if [[ -s $apt/$index/Packages ]]; then
  apt-cache "${opts[@]}" show "$INSTALL_PACKAGE" | grep -Fx "Package: $INSTALL_PACKAGE"
  test -n "$(find "$rpmroot" -name "$INSTALL_PACKAGE-[0-9]*.rpm" -print -quit)"
fi
