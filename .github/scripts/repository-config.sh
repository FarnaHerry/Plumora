# Shared by the downloadable repository definitions and the Linux packages.
base=https://farnaherry.github.io/Plumora

apt_source() {
  # APT 2.4+ scopes this inline key to the Plumora archive.
  printf 'Types: deb\nURIs: %s/apt/\nSuites: stable\nComponents: main\nArchitectures: amd64\nSigned-By:\n' "$base"
  sed -e 's/^$/./' -e 's/^/ /' platform/linux/plumora.asc
}

dnf_source() {
  cat <<EOF
[plumora]
name=Plumora
baseurl=$base/rpm/x86_64/
enabled=1
gpgcheck=1
repo_gpgcheck=1
gpgkey=$1
EOF
}
