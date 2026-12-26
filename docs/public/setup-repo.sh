#!/usr/bin/env bash
# Add the Pluma repository on a compatible x86-64 distribution.
set -euo pipefail
case ${1:-} in
  --repo-only|'') ;;
  *) echo "Usage: sudo bash setup-repo.sh [--repo-only]" >&2; exit 2 ;;
esac
[[ $EUID == 0 && $(uname -m) == x86_64 ]] || { echo 'Requires root and x86_64' >&2; exit 1; }
base=https://farnaherry.github.io/Pluma
key=8FE0D0E766B4FBEAFDF4F59236741EFF9A0166DC
work=$(mktemp -d)
trap 'rm -rf -- "$work"' EXIT
cd "$work"
fetch() { curl -fsSL --proto '=https' --proto-redir '=https' "$base/$1" -o "$2"; }
fetch apt/pluma.asc pluma.asc
actual=$(gpg --homedir "$work" --batch --show-keys --with-colons pluma.asc | awk -F: '$1=="pub"{p=1} $1=="fpr"&&p{print $10;p=0}')
[[ $actual == "$key" ]] || { echo 'Unexpected Pluma key' >&2; exit 1; }
if command -v apt-get >/dev/null; then
  install -Dm644 pluma.asc /etc/apt/keyrings/pluma-ink.asc
  echo "deb [arch=amd64 signed-by=/etc/apt/keyrings/pluma-ink.asc] $base/apt/ stable main" > pluma.list
  install -Dm644 pluma.list /etc/apt/sources.list.d/pluma-ink.list
  apt-get update
  if [[ -z ${1:-} ]]; then apt-get install pluma-ink; fi
elif command -v dnf >/dev/null; then
  install -Dm644 pluma.asc /etc/pki/rpm-gpg/PLUMA-INK
  cat > pluma.repo <<EOF
[pluma-ink]
name=Pluma Ink
baseurl=$base/rpm/x86_64/
enabled=1
gpgcheck=1
repo_gpgcheck=1
gpgkey=file:///etc/pki/rpm-gpg/PLUMA-INK
EOF
  install -Dm644 pluma.repo /etc/yum.repos.d/pluma-ink.repo
  if [[ -z ${1:-} ]]; then dnf install pluma-ink; fi
else
  echo 'APT or DNF required' >&2; exit 1
fi
