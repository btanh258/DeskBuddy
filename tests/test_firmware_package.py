import hashlib
from pathlib import Path
import sys
from tempfile import TemporaryDirectory
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
import firmware_package as ota


class PackageTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.scratch = TemporaryDirectory()
        cls.addClassCleanup(cls.scratch.cleanup)
        cls.root = Path(cls.scratch.name)
        cls.private_key = cls.root / "signing.pem"
        cls.other_key = cls.root / "wrong.pem"
        for key in (cls.private_key, cls.other_key):
            ota.openssl("genpkey", "-algorithm", "EC", "-pkeyopt", "ec_paramgen_curve:P-256", "-out", str(key))
        cls.public = ota.public_key(cls.private_key)
        cls.image = b"\xe9" + bytes(63) + ota.CYD_IMAGE_MARKER + b"2.0.2\0image" + cls.public
        raw = cls.root / "firmware.bin"
        raw.write_bytes(cls.image)
        package = cls.root / "signed.bin"
        ota.package(raw, cls.private_key, "v2.0.2", package)
        cls.valid = package.read_bytes()
        universal = cls.root / "universal.bin"
        ota.package_universal(raw, cls.private_key, "v2.0.2", universal)
        cls.universal = universal.read_bytes()

    def check(self, blob, public=None, version="2.0.2"):
        path = self.root / "candidate.bin"
        path.write_bytes(blob)
        ota.verify(path, self.public if public is None else public, version)

    def test_valid_round_trip_and_public_header(self):
        self.check(self.valid)
        header = self.root / "config.h"
        ota.key_header(self.private_key, header)
        self.assertIn(b"BEGIN PUBLIC KEY", header.read_bytes())
        self.assertNotIn(b"PRIVATE KEY", header.read_bytes())

    def test_payload_changes_lengths_and_unsigned_images_are_rejected(self):
        for candidate in (self.valid[:-1], self.valid + b"\0", self.valid[:-1] + b"!", self.image):
            with self.subTest(length=len(candidate)), self.assertRaises(ValueError):
                self.check(candidate)

    def test_universal_preserves_the_usb_image_and_rejects_mutations(self):
        self.check(self.universal)
        self.assertEqual(self.universal[:-ota.TRAILER_SIZE], self.image)
        changed = bytearray(self.universal)
        changed[20] ^= 1
        for candidate in (changed, self.universal[:-1], self.universal + b"\0", self.image):
            with self.subTest(length=len(candidate)), self.assertRaises(ValueError):
                self.check(candidate)
        with self.assertRaises(ValueError):
            self.check(self.universal, ota.public_key(self.other_key))

    def test_universal_rebuild_is_idempotent_and_can_produce_legacy_package(self):
        universal = self.root / "rebuild.bin"
        universal.write_bytes(self.universal)
        ota.package_universal(universal, self.private_key, "2.0.2", universal)
        self.assertEqual(universal.read_bytes(), self.universal)
        legacy = self.root / "legacy.bin"
        ota.package(universal, self.private_key, "2.0.2", legacy)
        self.assertTrue(legacy.read_bytes().startswith(ota.MAGIC))
        self.check(legacy.read_bytes())
        with self.assertRaises(ValueError):
            ota.package_universal(universal, self.other_key, "2.0.2", universal)

    def test_wrong_key_or_version_is_rejected(self):
        with self.assertRaises(ValueError):
            self.check(self.valid, ota.public_key(self.other_key))
        with self.assertRaises(ValueError):
            self.check(self.valid, version="2.0.3")

    def test_signed_wrong_board_is_rejected(self):
        manifest = ota.MANIFEST.pack(ota.MAGIC, 999, 2, 0, 2, len(self.image), hashlib.sha256(self.image).digest())
        signature = ota.openssl("dgst", "-sha256", "-sign", str(self.private_key), data=manifest)
        with self.assertRaises(ValueError):
            self.check(manifest + ota.SIGNATURE_SIZE.pack(len(signature)) + signature + self.image)

    def test_signer_rejects_wrong_target_build(self):
        raw = self.root / "wrong-target.bin"
        raw.write_bytes(self.image.replace(ota.CYD_IMAGE_MARKER, b"DeskBuddy-board:other:"))
        with self.assertRaises(ValueError):
            ota.package(raw, self.private_key, "2.0.2", self.root / "unexpected.bin")

    def test_both_signers_require_matching_embedded_key(self):
        raw = self.root / "missing-key.bin"
        output = self.root / "unexpected-package.bin"
        other_public = ota.public_key(self.other_key)
        for embedded_key in (b"", other_public):
            raw.write_bytes(self.image.replace(self.public, embedded_key))
            for sign in (ota.package, ota.package_universal):
                with self.subTest(signer=sign.__name__, has_key=bool(embedded_key)):
                    with self.assertRaisesRegex(ValueError, "does not embed"):
                        sign(raw, self.private_key, "2.0.2", output)
                    self.assertFalse(output.exists())

    def test_verifier_rejects_legacy_package_without_embedded_key(self):
        image = self.image.replace(self.public, b"")
        manifest = ota.MANIFEST.pack(ota.MAGIC, ota.CYD_BOARD, 2, 0, 2, len(image), hashlib.sha256(image).digest())
        signature = ota.openssl("dgst", "-sha256", "-sign", str(self.private_key), data=manifest)
        with self.assertRaisesRegex(ValueError, "does not embed"):
            self.check(manifest + ota.SIGNATURE_SIZE.pack(len(signature)) + signature + image)


if __name__ == "__main__":
    unittest.main()
