"""Linux-only storage tests. All writes are confined to temporary directories."""
import os
import runpy
import tempfile
import time
import unittest
from pathlib import Path
from unittest.mock import patch

tools = runpy.run_path(str(Path(__file__).resolve().parents[1]/"src"/"linux_storage.py"))
browse, stamp, erase = (tools[k] for k in ("browse", "stamp", "erase"))


@unittest.skipUnless(os.name == "posix" and Path("/proc/self/fdinfo").exists(), "Linux file descriptors")
class Storage(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.root = Path(tmp.name)

    def test_tree(self):
        branch = self.root/"Документы и фото"
        sub = branch/"nested"
        sub.mkdir(parents=True)
        (sub/"sample.txt").write_text("contents")
        keep = self.root/"keep"
        keep.write_text("outside")
        (branch/"link").symlink_to(keep)
        (sub/"cycle").symlink_to(self.root)
        items = browse(str(self.root), 0)["entries"]
        self.assertEqual(items[0][0], str(branch))
        self.assertEqual(items[1][1]*1048576, 7)
        with self.assertRaises((ValueError, OSError)):
            browse(str(sub/"cycle"), 0)
        with self.assertRaises(ValueError):
            erase(str(branch), items[0][5], "wrong")
        erase(str(branch), items[0][5], branch.name)
        self.assertFalse(branch.exists())
        self.assertEqual(keep.read_text(), "outside")

    def test_replaced(self):
        path = self.root/"sample"
        path.write_text("old")
        token = stamp(path.stat())
        path.rename(self.root/"saved")
        path.write_text("new")
        with self.assertRaises(ValueError):
            erase(str(path), token, path.name)
        self.assertEqual(path.read_text(), "new")
        erase(str(path), stamp(path.stat()), path.name)
        self.assertFalse(path.exists())

    def test_bounds(self):
        for target in ("/", "/etc", "/home", "/usr", "/mnt/c/example", "/proc/self", "/sys",
                       "/var/../test", "/dev/null", "example", "/run/a", "/tmp//child"):
            with patch.dict(erase.__globals__, walk=lambda *args: self.fail("unsafe walk")):
                with self.assertRaises(ValueError):
                    erase(target, "", target.split("/")[-1])
        for i in range(304):
            (self.root/str(i)).touch()
        page = browse(str(self.root), 0)
        self.assertEqual(len(page["entries"]), 300)
        self.assertEqual(len(browse(str(self.root), page["more"])["entries"]), 4)

    def test_properties_and_preview(self):
        details = tools["details"]
        sub = self.root/"empty"
        sub.mkdir()
        text = self.root/"text"
        text.write_text("Русский текст", encoding="utf-8")
        (self.root/"link").symlink_to(text)
        props = details(str(self.root))
        self.assertEqual((props["dirs"], props["files"], props["symlinks"]), (1, 1, 1))
        self.assertEqual(props["inode"], self.root.stat().st_ino)
        self.assertEqual(details(str(sub))["files"], 0)
        self.assertEqual(details(str(text), True)["text"], "Русский текст")
        self.assertNotIn("text", details(str(self.root/"link"), True))
        text.write_bytes(b"a"*67000)
        data = details(str(text), True)
        self.assertTrue(data["truncated"])
        self.assertEqual(len(data["text"]), 65536)
        text.write_bytes(b"\0test")
        self.assertTrue(details(str(text), True)["binary"])

    def test_transfer(self):
        src = self.root/"source"
        src.mkdir()
        doc = src/"file"
        doc.write_bytes(b"content")
        def transfer(op, path, dest, name, token=None):
            return tools["transfer"](dict(action=op, folder=str(path), destination=str(dest),
                                     name=name, revision=token or stamp(path.lstat())))
        with self.assertRaises(ValueError):
            transfer("copy", src, src, "child")
        with self.assertRaises(ValueError):
            transfer("move", doc, self.root, "moved", "stale")
        transfer("copy", src, self.root, "clone")
        self.assertEqual((self.root/"clone"/"file").read_bytes(), b"content")
        with self.assertRaises(FileExistsError):
            transfer("move", doc, self.root/"clone", "file")
        transfer("move", doc, self.root, "moved")
        transfer("rename", self.root/"moved", self.root, "renamed")
        self.assertFalse(doc.exists())
        self.assertEqual((self.root/"renamed").read_bytes(), b"content")
        (src/"link").symlink_to(self.root/"renamed")
        with self.assertRaises(ValueError):
            transfer("copy", src/"link", self.root, "invalid")
        self.assertFalse((self.root/"invalid").exists())
        (src/"other").write_text("data")
        with self.assertRaises(ValueError):
            transfer("copy", src, self.root, "partial")
        self.assertFalse((self.root/"partial").exists())
        self.assertFalse(list(self.root.glob(".pulse-copy-*")))
        self.assertEqual((self.root/"renamed").read_bytes(), b"content")

    def test_old_rotations(self):
        old = time.time() - 15*86400
        for name in ("syslog.4.gz", "syslog.2.gz", "other.gz", "auth.log.3.gz", "syslog"):
            path = self.root/name
            path.write_bytes(b"log")
            if name != "syslog.2.gz":
                os.utime(path, (old, old))
        (self.root/"kern.log.5.gz").symlink_to(self.root/"syslog")
        fd = os.open(self.root, os.O_DIRECTORY)
        try:
            self.assertGreater(tools["rotated"](fd), 0)
            tools["rotated"](fd, True)
        finally:
            os.close(fd)
        self.assertFalse((self.root/"syslog.4.gz").exists())
        self.assertEqual(len(list(self.root.iterdir())), 5)

    def test_cache(self):
        cache = tools["cache"]
        with self.assertRaises(ValueError):
            cache("invalid")
        with patch.dict(cache.__globals__, measure=lambda p: 8, rotated=lambda *a: 3,
                        directory=lambda _: tools["directory"](tools["parts"](str(self.root)))), \
             patch("os.path.isdir", return_value=True), patch("shutil.which", return_value=True), \
             patch("subprocess.run") as run:
            cache("")
            run.assert_not_called()
            cache("journal")
            self.assertEqual(run.call_args.args[0], ["journalctl", "--vacuum-time=14d"])
            run.reset_mock()
            cache("apt,journal")
            self.assertEqual(run.call_count, 2)
            run.reset_mock()
            with self.assertRaises(ValueError):
                cache("apt,other")
            run.assert_not_called()
            cache("recommended")
            self.assertEqual(run.call_count, 4)


if __name__ == "__main__":
    unittest.main()
