#!/usr/bin/env python3
"""Write the signed update manifest (update.json) for a firmware build.

    python3 sign_release.py <firmware.bin> <version> <bin-url> <out-update.json> [notes] [product]

The private key comes from the SIGNING_KEY environment variable (PEM text),
set as a GitHub Actions secret. Units only install firmware whose manifest is
signed with it. The signed message is:

    <product>|<version>|<size>|<sha256 hex>

where <product> is "C130J-HDD-Radar" for the 2.4" ornament (the default) and
"C130J-HDD-Radar-WS35" for the 3.5" desktop, so neither can install the other's firmware.
"""
import base64, hashlib, json, os, sys
from cryptography.hazmat.primitives import hashes, serialization
from cryptography.hazmat.primitives.asymmetric import ec


def main():
    if len(sys.argv) < 5:
        sys.exit(__doc__)
    bin_path, version, url, out = sys.argv[1:5]
    notes = sys.argv[5] if len(sys.argv) > 5 else ""
    product = sys.argv[6] if len(sys.argv) > 6 else "C130J-HDD-Radar"
    key_pem = os.environ.get("SIGNING_KEY", "").strip()
    if not key_pem:
        sys.exit("SIGNING_KEY is not set (add it under Settings > Secrets and variables > Actions)")
    key = serialization.load_pem_private_key(key_pem.encode(), password=None)

    data = open(bin_path, "rb").read()
    sha = hashlib.sha256(data).hexdigest()
    msg = f"{product}|{version}|{len(data)}|{sha}".encode()
    sig = key.sign(msg, ec.ECDSA(hashes.SHA256()))
    key.public_key().verify(sig, msg, ec.ECDSA(hashes.SHA256()))   # sanity check

    manifest = {
        "version": version,
        "notes": notes[:180],
        "url": url,
        "size": len(data),
        "sha256": sha,
        "sig": base64.b64encode(sig).decode(),
    }
    with open(out, "w") as f:
        json.dump(manifest, f, indent=2)
    print(f"signed {product} {version}: {len(data)} bytes, sha256 {sha}")


if __name__ == "__main__":
    main()
