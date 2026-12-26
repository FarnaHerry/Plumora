#!/usr/bin/env bash
# Source in a signing step on an ephemeral runner.
set -euo pipefail
umask 077
export GNUPGHOME
GNUPGHOME=$(mktemp -d)
trap 'gpgconf --kill gpg-agent || true; rm -rf -- "$GNUPGHOME"' EXIT
printf '%s\n' "${PRIVATE_KEY:?}" | gpg --batch --import
unset PRIVATE_KEY
fingerprint=$(gpg --batch --show-keys --with-colons platform/linux/plumora.asc | awk -F: '$1=="fpr" {print $10; exit}')
[[ $fingerprint =~ ^[A-F0-9]{40}$ ]]
gpg --batch --list-secret-keys "$fingerprint" >/dev/null
printf '%s\n' "${PASSPHRASE:?}" > "$GNUPGHOME/passphrase"
unset PASSPHRASE
umask 022
sign() {
  gpg --batch --yes --pinentry-mode loopback --passphrase-file "$GNUPGHOME/passphrase" \
    --local-user "$fingerprint" --digest-algo SHA256 --armor "$@"
}
