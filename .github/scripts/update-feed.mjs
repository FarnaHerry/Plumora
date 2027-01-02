import { createPrivateKey, createPublicKey, sign, verify } from 'node:crypto';
import { readFileSync } from 'node:fs';

const [version, sha256, length, setup, extra] = readFileSync(0, 'utf8').trim().split(/\r?\n/);
const size = Number(length);
// A Pages rebuild can still target a previously published installer.
const expected = /^0\.1\.[12]$/.test(version) ? 'Plumora-windows-x64-Setup.exe'
  : /^0\.1\.([3-9]|1[0-4])$/.test(version) ? `Plumora-v${version}-windows-x64-Setup.exe`
  : `Plumora-${version}-windows-x86_64.exe`;
if (!/^\d+\.\d+\.\d+$/.test(version) || !/^[a-f0-9]{64}$/.test(sha256)
    || !Number.isSafeInteger(size) || size <= 0 || extra !== undefined
    || setup !== expected) {
  throw Error('Invalid verified installer metadata');
}
const key = createPrivateKey({
  key: Buffer.from(process.env.DESKTOP_UPDATE_SIGNING_KEY, 'base64'), format: 'der', type: 'pkcs8'
});
const publicKey = createPublicKey(key);
const pinned = readFileSync('platform/windows/update-key.txt', 'utf8').trim();
if (key.asymmetricKeyType !== 'ed25519' ||
    publicKey.export({ format: 'jwk' }).x !== Buffer.from(pinned, 'base64').toString('base64url')) {
  throw Error('Signing key does not match the public key in Plumora');
}
const platform = 'windows', arch = 'x64', format = 'windows_setup_exe';
// Exact bytes of desktopupdater::CanonicalSignaturePayload, without a trailing LF.
const payload = Buffer.from(['huxerui-update-v1', version, platform, arch, format, sha256, size].join('\n'));
const signature = sign(null, payload, key);
if (!verify(null, payload, publicKey, signature)) throw Error('Invalid update signature');
// Keep the updater protocol's x64 identifier. Only the verified asset name uses x86_64.
const url = `https://github.com/FarnaHerry/Plumora/releases/download/v${version}/${setup}`;
console.log(JSON.stringify({ schema_version: 1, version, channel: 'stable',
  assets: [{ platform, arch, format, url, sha256, size, ed25519_sig: signature.toString('base64') }] }));
