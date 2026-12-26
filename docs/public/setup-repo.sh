#!/usr/bin/env bash
# Add the Plumora repository on a compatible x86-64 distribution.
set -euo pipefail
case ${1:-} in
  --repo-only|'') ;;
  *) echo "Usage: sudo bash setup-repo.sh [--repo-only]" >&2; exit 2 ;;
esac
[[ $EUID == 0 && $(uname -m) == x86_64 ]] || { echo 'Requires root and x86_64' >&2; exit 1; }
package=pluma-ink
base=https://farnaherry.github.io/Plumora
key=8FE0D0E766B4FBEAFDF4F59236741EFF9A0166DC
work=$(mktemp -d)
trap 'rm -rf -- "$work"' EXIT
cd "$work"
fetch() { curl -fsSL --proto '=https' --proto-redir '=https' "$base/$1" -o "$2"; }
fetch apt/plumora.asc plumora.asc
actual=$(gpg --homedir "$work" --batch --show-keys --with-colons plumora.asc | awk -F: '$1=="pub"{p=1} $1=="fpr"&&p{print $10;p=0}')
[[ $actual == "$key" ]] || { echo 'Unexpected Plumora key' >&2; exit 1; }
if command -v apt-get >/dev/null; then
  install -Dm644 plumora.asc /etc/apt/keyrings/plumora.asc
  echo "deb [arch=amd64 signed-by=/etc/apt/keyrings/plumora.asc] $base/apt/ stable main" > plumora.list
  install -Dm644 plumora.list /etc/apt/sources.list.d/plumora.list
  apt-get update
  if [[ -z ${1:-} ]]; then apt-get install "$package"; fi
elif command -v dnf >/dev/null; then
  install -Dm644 plumora.asc /etc/pki/rpm-gpg/PLUMORA
  cat > plumora.repo <<EOF
[plumora]
name=Plumora
baseurl=$base/rpm/x86_64/
enabled=1
gpgcheck=1
repo_gpgcheck=1
gpgkey=file:///etc/pki/rpm-gpg/PLUMORA
EOF
  install -Dm644 plumora.repo /etc/yum.repos.d/plumora.repo
  if [[ -z ${1:-} ]]; then dnf install "$package"; fi
else
  echo 'APT or DNF required' >&2; exit 1
fi
