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
        cls.image = b"\xe9" + bytes(63) + ota.CYD_IMAGE_MARKER + b"2.0.2\0image"
        raw = cls.root / "firmware.bin"
        raw.write_bytes(cls.image)
        package = cls.root / "signed.bin"
        ota.package(raw, cls.private_key, "v2.0.2", package)
        cls.valid = package.read_bytes()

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


if __name__ == "__main__":
    unittest.main()
