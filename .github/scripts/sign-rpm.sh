#!/usr/bin/env bash
source .github/scripts/signing.sh
rpm --dbpath "$GNUPGHOME/rpmdb" --import platform/linux/pluma.asc
for file in packages/*.rpm; do
  rpmsign --define "__gpg /usr/bin/gpg" --define "_gpg_name $fingerprint" \
    --define "_gpg_digest_algo sha256" --define "_gpg_path $GNUPGHOME" \
    --define "_gpg_sign_cmd_extra_args --batch --pinentry-mode loopback --passphrase-file $GNUPGHOME/passphrase" \
    --resign "$file"
  rpm --dbpath "$GNUPGHOME/rpmdb" --checksig --verbose "$file" | grep -i 'signature.*: OK'
done
(cd packages && sha256sum Pluma-* pluma-ink* > SHA256SUMS)
sign --detach-sign packages/SHA256SUMS
