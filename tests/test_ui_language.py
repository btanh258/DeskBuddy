import re
import unittest
from pathlib import Path


SRC = Path(__file__).resolve().parents[1] / "src"
STRING = r'"((?:\\.|[^"\\])*)"'
TOKEN_OR_COMMENT = re.compile(r'"(?:\\.|[^"\\])*"|//[^\n]*|/\*.*?\*/', re.DOTALL)
NOTIFICATION = re.compile(
    r'\b(?:uiShowReminder|uiShowToast|uiSetWifiStatus|uiSetUpdateStatus|notify|wifiStatus|updateStatus|fail)'
    r'\s*\(((?:"(?:\\.|[^"\\])*"|[^";)])*)\)',
    re.DOTALL,
)


class UiLanguageTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        table = (SRC / "ui_language.cpp").read_text(encoding="utf-8")
        cls.keys = re.findall(r'^\s*\{' + STRING + r',', table, re.MULTILINE)

    def test_translation_keys_are_unique_and_sorted(self):
        self.assertEqual(self.keys, sorted(set(self.keys)))

    def test_builtin_notifications_have_vietnamese_text(self):
        for name in ("main.cpp", "ui.cpp", "sim_buttons.cpp", "firmware_verify.cpp"):
            source = (SRC / name).read_text(encoding="utf-8")
            source = TOKEN_OR_COMMENT.sub(lambda token: token[0] if token[0].startswith('"') else " ", source)
            for call in NOTIFICATION.finditer(source):
                for value in re.findall(STRING, call[1]):
                    if value and not value.endswith(".gcode"):
                        with self.subTest(file=name, text=value):
                            self.assertIn(value, self.keys)
