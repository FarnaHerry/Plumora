#!/usr/bin/env bash
# Add the signed Plumora repository and install the latest stable package.
set -euo pipefail
package=plumora
base=https://farnaherry.github.io/Plumora
key=8FE0D0E766B4FBEAFDF4F59236741EFF9A0166DC

setup_apt() {
  local sources=/etc/apt/sources.list.d/plumora.sources
  local list=/etc/apt/sources.list.d/plumora.list
  if [[ -e $sources ]]; then
    # Reuse the inline key installed by the site's previous manual instructions.
    {
      printf 'Types: deb\nURIs: %s/apt/\nSuites: stable\nComponents: main\nArchitectures: amd64\nSigned-By:\n' "$base"
      sed -e 's/^$/./' -e 's/^/ /' plumora.asc
    } > plumora.sources
    if [[ -e $list ]] || ! cmp -s plumora.sources "$sources"; then
      echo "Conflicting Plumora sources. Check $sources and $list." >&2
      exit 1
    fi
  else
    install -Dm644 plumora.asc /etc/apt/keyrings/plumora.asc
    echo "deb [arch=amd64 signed-by=/etc/apt/keyrings/plumora.asc] $base/apt/ stable main" > plumora.list
    install -Dm644 plumora.list "$list"
  fi
  apt-get -o APT::Update::Error-Mode=any update
  if [[ -z ${1:-} ]]; then apt-get install -y "$package"; fi
}

setup_dnf() {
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
  if [[ -z ${1:-} ]]; then dnf -y --refresh install "$package"; fi
}

main() {
  if (( $# > 1 )) || [[ -n ${1:-} && $1 != --repo-only ]]; then
    echo 'Usage: sudo bash setup-repo.sh [--repo-only]' >&2
    exit 2
  fi
  [[ $EUID == 0 && $(uname -m) == x86_64 ]] || { echo 'Requires root and x86_64' >&2; exit 1; }
  local manager actual
  if command -v apt-get >/dev/null; then
    manager=setup_apt
  elif command -v dnf >/dev/null; then
    manager=setup_dnf
  else
    echo 'APT or DNF required' >&2
    exit 1
  fi

  work=$(mktemp -d)
  trap 'rm -rf -- "$work"' EXIT
  cd "$work"
  curl -fsSL --proto '=https' --proto-redir '=https' "$base/apt/plumora.asc" -o plumora.asc
  actual=$(gpg --homedir "$work" --batch --show-keys --with-colons plumora.asc |
    awk -F: '$1=="pub"{p=1} $1=="fpr"&&p{print $10;p=0}')
  [[ $actual == "$key" ]] || { echo 'Unexpected Plumora key' >&2; exit 1; }
  "$manager" "$@"
}

# Read all definitions first. Package managers must not read the script from stdin.
main "$@" </dev/null
