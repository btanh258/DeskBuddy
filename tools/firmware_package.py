#!/usr/bin/env python3
"""Create and verify DeskBuddy CYD signed OTA packages with OpenSSL."""

import argparse
import hashlib
from pathlib import Path
import os
import re
import shutil
import struct
import subprocess
import sys
from tempfile import TemporaryDirectory


MAGIC = b"DBOTA001"
TRAILER_MAGIC = b"DBOTA002"
CYD_BOARD = 1
MANIFEST = struct.Struct(">8sIIIII32s")
SIGNATURE_SIZE = struct.Struct(">H")
MAX_SIGNATURE = 72
TRAILER_SIZE = MANIFEST.size + SIGNATURE_SIZE.size + MAX_SIGNATURE
MAX_IMAGE_SIZE = 0x1E0000
CYD_IMAGE_MARKER = b"DeskBuddy-board:JC2432W328C-ST7789:"
FIRMWARE_VERSION = Path(__file__).resolve().parents[1] / "include" / "version.h"


def openssl(*args, data=None):
    executable = os.environ.get("DESKBUDDY_OPENSSL") or shutil.which("openssl")
    if not executable and os.name == "nt":
        git = Path(os.environ.get("ProgramFiles", "C:/Program Files")) / "Git/usr/bin/openssl.exe"
        if git.is_file():
            executable = git
    if not executable:
        raise ValueError("OpenSSL is required. Set DESKBUDDY_OPENSSL to its executable if needed.")
    result = subprocess.run([executable, *args], input=data, capture_output=True, check=False)
    if result.returncode:
        raise ValueError(f"OpenSSL {args[0]} failed. Check the key file or signature.")
    return result.stdout


def version_parts(value):
    if not re.fullmatch(r"v?(\d{1,6}\.){2}\d{1,6}", value, re.ASCII):
        raise ValueError("A version in the form vX.Y.Z is required.")
    return tuple(int(part) for part in value.removeprefix("v").split("."))


def check_p256(public):
    description = openssl("pkey", "-pubin", "-text_pub", "-noout", data=public)
    if b"ASN1 OID: prime256v1" not in description:
        raise ValueError("An ECDSA P-256 key is required.")
    return public


def public_key(private_key):
    return check_p256(openssl("pkey", "-in", str(private_key), "-pubout"))


def key_header(private_key, path):
    pem = public_key(private_key).decode("ascii")
    path.write_text(f'#pragma once\nconstexpr char OtaPublicKeyPem[] = R"PEM({pem})PEM";\n', encoding="ascii")


def validate_image(image, version):
    if not 24 < len(image) <= MAX_IMAGE_SIZE or image[0] != 0xE9 or image[12:14] != b"\0\0":
        raise ValueError("Use a raw ESP32 application image that fits the CYD OTA slot.")
    version_text = ".".join(map(str, version)).encode("ascii")
    if CYD_IMAGE_MARKER + version_text + b"\0" not in image:
        raise ValueError("The image was not built for the CYD ST7789 and requested version.")


def image_has_trailer(blob):
    return (len(blob) >= TRAILER_SIZE and
            blob[-TRAILER_SIZE:-TRAILER_SIZE + len(TRAILER_MAGIC)] == TRAILER_MAGIC)


def signed_manifest(image, private_key, target_version, magic):
    validate_image(image, target_version)
    manifest = MANIFEST.pack(magic, CYD_BOARD, *target_version, len(image), hashlib.sha256(image).digest())
    signature = openssl("dgst", "-sha256", "-sign", str(private_key), data=manifest)
    if not 8 <= len(signature) <= MAX_SIGNATURE:
        raise ValueError("Unexpected ECDSA signature length.")
    return manifest + SIGNATURE_SIZE.pack(len(signature)) + signature


def package(image_path, private_key, version, output):
    public = public_key(private_key)
    image = image_path.read_bytes()
    if image_has_trailer(image):
        verify(image_path, public, version)
        image = image[:-TRAILER_SIZE]
    output.write_bytes(signed_manifest(image, private_key, version_parts(version), MAGIC) + image)


def package_universal(image_path, private_key, version, output):
    public = public_key(private_key)
    image = image_path.read_bytes()
    if image_has_trailer(image):
        verify(image_path, public, version)
        if public not in image[:-TRAILER_SIZE]:
            raise ValueError("Firmware does not embed the signing key's public half.")
        if image_path != output:
            output.write_bytes(image)
        return
    if len(image) + TRAILER_SIZE > MAX_IMAGE_SIZE:
        raise ValueError("Signed firmware does not fit in the CYD OTA slot.")
    if public not in image:
        raise ValueError("Firmware does not embed the signing key's public half.")
    trailer = signed_manifest(image, private_key, version_parts(version), TRAILER_MAGIC)
    output.write_bytes(image + trailer.ljust(TRAILER_SIZE, b"\0"))


def verify(package_path, public_pem, version):
    public = check_p256(public_pem)
    blob = package_path.read_bytes()
    if len(blob) < MANIFEST.size + SIGNATURE_SIZE.size:
        raise ValueError("Incomplete signed package.")
    universal = image_has_trailer(blob)
    envelope = blob[-TRAILER_SIZE:] if universal else blob
    manifest = envelope[:MANIFEST.size]
    (signature_size,) = SIGNATURE_SIZE.unpack_from(envelope, MANIFEST.size)
    magic, board, major, minor, patch, size, digest = MANIFEST.unpack(manifest)
    if (magic != (TRAILER_MAGIC if universal else MAGIC) or board != CYD_BOARD
            or not 8 <= signature_size <= MAX_SIGNATURE
            or not 24 < size <= MAX_IMAGE_SIZE or (major, minor, patch) != version_parts(version)):
        raise ValueError("Signed package metadata does not match the requested CYD version.")
    signature_start = MANIFEST.size + SIGNATURE_SIZE.size
    signature_end = signature_start + signature_size
    signature = envelope[signature_start:signature_end]
    if universal and (len(blob) > MAX_IMAGE_SIZE or any(envelope[signature_end:])):
        raise ValueError("Invalid signed firmware trailer.")
    image = blob[:-TRAILER_SIZE] if universal else blob[signature_end:]
    if len(signature) != signature_size or len(image) != size or hashlib.sha256(image).digest() != digest:
        raise ValueError("Signed package image length or SHA-256 does not match.")
    validate_image(image, (major, minor, patch))
    with TemporaryDirectory() as scratch:
        pem = Path(scratch) / "key.pem"
        sig = Path(scratch) / "signature.der"
        pem.write_bytes(public)
        sig.write_bytes(signature)
        openssl("dgst", "-sha256", "-verify", str(pem), "-signature", str(sig), data=manifest)


def main():
    cli = argparse.ArgumentParser(description=__doc__)
    commands = cli.add_subparsers(dest="command", required=True)
    header = commands.add_parser("key-header", help="embed the public half of a release signing key")
    header.add_argument("private_key", type=Path)
    header.add_argument("output", type=Path)
    signer = commands.add_parser("sign", help="sign a raw CYD application binary")
    signer.add_argument("image", type=Path)
    signer.add_argument("private_key", type=Path)
    signer.add_argument("output", type=Path)
    signer.add_argument("--version")
    signer.add_argument("--universal", action="store_true", help="keep the image flashable over USB")
    verifier = commands.add_parser("verify", help="verify the image, signature and target version")
    verifier.add_argument("package", type=Path)
    verifier.add_argument("public_key", type=Path)
    verifier.add_argument("--version", required=True)
    args = cli.parse_args()
    try:
        if args.command == "key-header":
            key_header(args.private_key, args.output)
        elif args.command == "sign":
            version = args.version
            if not version:
                match = re.search(r'^#define DESKBUDDY_VERSION "([^"]+)"', FIRMWARE_VERSION.read_text(), re.MULTILINE)
                if not match:
                    raise ValueError("Firmware version is missing from include/version.h.")
                version = match[1]
            sign = package_universal if args.universal else package
            sign(args.image, args.private_key, version, args.output)
        else:
            verify(args.package, args.public_key.read_bytes(), args.version)
            print("CYD package signature, version and image verified.")
    except (OSError, ValueError) as error:
        print(error, file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
