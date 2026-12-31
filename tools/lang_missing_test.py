#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""lang_missing.py --check fails for each kind of gap, in a small source tree"""
import contextlib
import io
import pathlib
import shutil
import tempfile
import unittest
from unittest import mock

import lang_missing

PHRASE = """<phrase>
  id: {id}
  desc:
  user: core
  <source>
    *: "{english}"
  </source>
  <dest>
    *: "{text}"
  </dest>
  <voice>
    *: ""
  </voice>
</phrase>
"""


def lang(**texts):
    """{id: text, or (the English it was translated from, text)}"""
    pairs = {name: text if isinstance(text, tuple) else (text, text)
             for name, text in texts.items()}
    return "".join(PHRASE.format(id=name, english=english, text=text)
                   for name, (english, text) in pairs.items())


class Check(unittest.TestCase):
    def setUp(self):
        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        self.root = pathlib.Path(folder.name)
        plugins = self.root / "apps/plugins"
        self.write("apps/lang/english.lang", lang(LANG_YES="Yes"))
        self.write("apps/lang/polski.lang", lang(LANG_YES=("Yes", "Tak")))
        self.write("apps/plugins/lib/ui/lang/english.lang", lang(UI_BACK="Back"))
        self.write("apps/plugins/lib/ui/lang/polski.lang",
                   lang(UI_BACK=("Back", "Wstecz")))
        self.write("apps/plugins/lib/ui/ui_widgets.h",
                   "#define UI_TOAST_SIZE 21 /* bytes */\n")
        self.write("apps/plugins/notes/notes.c",
                   '#include "plugintexts/notes.h"\n')
        self.write("apps/plugins/notes/lang/english.lang",
                   lang(NOTES_SIZE="%d lines", NOTES_OF="{1} of {2}"))
        self.polish = dict(NOTES_SIZE=("%d lines", "Wiersze: %d"),
                           NOTES_OF=("{1} of {2}", "{1} z {2}"))
        self.write("apps/plugins/notes/lang/polski.lang", lang(**self.polish))
        self.write("apps/plugins/names/polski.plugins",
                   "# a comment\nnotes=Notatki\n")
        self.write("apps/plugins/old.c", "")
        self.write("apps/plugins/SUBDIRS", "/* a comment\nabout */\nnotes\n")
        self.write("apps/plugins/SOURCES", "#ifdef HAVE_KEYS\nold.c\n#endif\n")
        self.write("firmware/export/config.h", "#ifdef HAVE_CAMERA\n#endif\n")
        (self.root / "tools").mkdir()
        shutil.copy(lang_missing.ROOT / "tools/plugin_texts.pl",
                    self.root / "tools")
        for name, value in dict(ROOT=self.root, PLUGINS=plugins,
                                ENGLISH_ONLY={"old": "old"}, ENGLISH_UNTIL={},
                                ENGLISH_IN_PART={}).items():
            patch = mock.patch.object(lang_missing, name, value)
            patch.start()
            self.addCleanup(patch.stop)

    def write(self, name, content):
        path = self.root / name
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(content, encoding="utf-8")

    def check(self):
        """(does it pass?, what it says)"""
        said = io.StringIO()
        with mock.patch("sys.argv", ["lang_missing.py", "--check"]), \
                contextlib.redirect_stdout(said):
            try:
                lang_missing.main()
            except SystemExit as end:
                return not end.code, said.getvalue()
        return True, said.getvalue()

    def assert_fault(self, *words):
        passes, said = self.check()
        self.assertFalse(passes)
        for word in words:
            self.assertIn(word, said)

    def test_complete(self):
        self.assertTrue(self.check()[0])

    def test_missing_in_the_core(self):
        self.write("apps/lang/english.lang", lang(LANG_YES="Yes", LANG_NO="No"))
        self.assert_fault("LANG_NO: polski")

    def test_missing_in_a_plugin(self):
        del self.polish["NOTES_OF"]
        self.write("apps/plugins/notes/lang/polski.lang", lang(**self.polish))
        self.assert_fault("NOTES_OF: polski")

    def test_language_missing_in_a_plugin(self):
        (self.root / "apps/plugins/notes/lang/polski.lang").unlink()
        self.assert_fault("NOTES_OF, NOTES_SIZE: polski")

    def test_empty(self):
        self.write("apps/lang/polski.lang", lang(LANG_YES=("Yes", "")))
        self.assert_fault("LANG_YES: polski")

    def test_changed_english(self):
        self.write("apps/lang/english.lang", lang(LANG_YES="Yes, please"))
        self.assert_fault("LANG_YES: polski")

    def test_wrong_conversion(self):
        self.polish["NOTES_SIZE"] = ("%d lines", "Wiersze: %s")
        self.write("apps/plugins/notes/lang/polski.lang", lang(**self.polish))
        self.assert_fault("NOTES_SIZE: polski")

    def test_plural_form_of_the_language(self):
        forms = {f"NOTES_{form}": ("%d notes", "Notatki: %d")
                 for form in ("ONE", "TWO", "FEW", "MANY", "OTHER")}
        english = {name: text for name, (text, _) in forms.items()}
        self.write("apps/plugins/notes/lang/english.lang", lang(**english))
        del forms["NOTES_TWO"]      # Polish has none
        self.write("apps/plugins/notes/lang/polski.lang", lang(**forms))
        self.assertTrue(self.check()[0])
        del forms["NOTES_FEW"]
        self.write("apps/plugins/notes/lang/polski.lang", lang(**forms))
        self.assert_fault("NOTES_FEW: polski")

    def test_name_like_a_plural_form(self):
        forms = {f"NOTES_{form}": ("%d notes", "Notatki: %d")
                 for form in ("ONE", "TWO", "FEW", "MANY", "OTHER")}
        english = {name: text for name, (text, _) in forms.items()}
        self.write("apps/plugins/notes/lang/english.lang",
                   lang(**english, NOTES_BEST="Best"))
        self.write("apps/plugins/notes/lang/polski.lang", lang(**forms))
        self.assert_fault("NOTES_BEST: polski")

    def test_name_of_a_plugin(self):
        self.write("apps/plugins/names/polski.plugins", "clock=Zegar\n")
        self.write("apps/plugins/names/english.plugins", "notes=Notes\n")
        self.assert_fault("notes: polski")

    def test_language_missing_in_all_plugins(self):
        self.write("apps/lang/svenska.lang", lang(LANG_YES=("Yes", "Ja")))
        self.assert_fault("NOTES_OF, NOTES_SIZE: svenska", "UI_BACK: svenska",
                          "notes: svenska")
        with mock.patch.object(lang_missing, "WITHOUT_FONT", {"svenska"}):
            self.assertTrue(self.check()[0])

    def test_texts_in_the_c(self):
        self.write("apps/plugins/SOURCES", "old.c\nnew.c\n")
        self.write("apps/plugins/new.c", 'ui_run("Hello");\n')
        self.assert_fault("new has its texts in the C")

    def test_exception_out_of_date(self):
        self.write("apps/plugins/SOURCES", "")
        self.assert_fault("old isn't in English only any more")

    def test_exception_until_a_define(self):
        self.write("apps/plugins/SOURCES", "old.c\ncamera.c\n")
        self.write("apps/plugins/camera.c", "")
        with mock.patch.object(lang_missing, "ENGLISH_UNTIL",
                               {"camera": "HAVE_CAMERA"}):
            self.assertTrue(self.check()[0])
            self.write("firmware/export/config.h", "#define HAVE_CAMERA\n")
            self.assert_fault("camera")

    def toast(self, code, english="%d lines", polish="Wiersze: %d"):
        """Does it pass, with this in the C and as NOTES_SIZE?"""
        self.write("apps/plugins/notes/notes.c",
                   '#include "plugintexts/notes.h"\n' + code)
        self.write("apps/plugins/notes/lang/english.lang",
                   lang(NOTES_SIZE=english, NOTES_OF="{1} of {2}"))
        self.polish["NOTES_SIZE"] = (english, polish)
        self.write("apps/plugins/notes/lang/polski.lang", lang(**self.polish))
        return self.check()

    def assert_too_long(self, code):
        """And only as a toast"""
        self.assertTrue(self.toast("", "Big", "Wielkie jak s\u0142o\u0144")[0])
        self.assertTrue(self.toast(code, "Big", "Wielkie jak s\u0142o\u0144")[0])
        passes, said = self.toast(code, "Big", "Wielkie jak s\u0142onie\u0144")
        self.assertFalse(passes)
        self.assertIn("polski.lang: NOTES_SIZE is a toast: 21 bytes", said)

    def test_toast(self):
        self.assert_too_long("void f(void)\n{\n"
                             "    ui_toast(ui_tr(NOTES_SIZE)); /* it's */\n}\n")
        self.assert_too_long("void f(void)\n{\n    ui_toast_long(ui_tr(a\n"
                             "        ? NOTES_OTHER : NOTES_SIZE));\n}\n")

    def test_toast_made_before(self):
        self.assert_too_long("void f(void)\n{\n    char text[9];\n"
                             "    rb->snprintf(text, sizeof(text),\n"
                             "                 ui_tr(NOTES_SIZE), 1);\n"
                             "    ui_toast(text);\n}\n")
        self.assert_too_long("void f(void)\n{\n"
                             "    int text = a ? 0 : NOTES_SIZE;\n"
                             "    ui_toast(ui_tr(text));\n}\n")
        self.assert_too_long("#define TEXT ui_tr(NOTES_SIZE)\n"
                             "void f(void)\n{\n    ui_toast(TEXT);\n}\n")

    def test_toast_from_a_table(self):
        self.assert_too_long("static const ui_text_id t[] = {\n"
                             "    [A] = NOTES_SIZE,\n};\n"
                             "void f(int i)\n{\n"
                             "    ui_toast(ui_tr(t[i]));\n}\n")

    def test_toast_through_functions(self):
        self.assert_too_long("static void say(int a, int text)\n{\n"
                             "    ui_toast(ui_tr(text));\n}\n"
                             "void f(void)\n{\n    say(1, NOTES_SIZE);\n}\n")
        self.assert_too_long("static int name(void)\n{\n"
                             "    return NOTES_SIZE;\n}\n"
                             "void f(void)\n{\n    ui_toast(name());\n}\n")

    def test_toast_with_values(self):
        code = "void f(void)\n{\n    ui_toast(ui_tr(NOTES_SIZE));\n}\n"
        self.assertTrue(self.toast(code, "%d", "Mam wierszy: %d")[0])
        self.assertFalse(self.toast(code, "%d", "Moich wierszy jest: %d")[0])
        self.assertTrue(self.toast(code, "%s", "Nazwa: %s")[0])
        self.assertFalse(self.toast(code, "%s", "Jego nazwa: %s")[0])

    def test_toast_of_no_known_text(self):
        passes, said = self.toast("void f(void)\n{\n    ui_toast(what);\n}\n")
        self.assertFalse(passes)
        self.assertIn("notes/notes.c: f(): which text", said)


if __name__ == "__main__":
    unittest.main()
