"""Fixtures for the embedded Linux inspector. No real settings or services changed."""
import contextlib
import hashlib
import io
import sys
import json
import os
import runpy
import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch

probe = runpy.run_path(str(Path(__file__).resolve().parents[1]/"src"/"linux_inspect.py"))
parse = probe["parse_config"]
edit = probe["edit_config"]
config = probe["config"]
sample = b"[boot]\ncommand=echo untouched\n[network]\ngenerateResolvConf=false\n"


class Inspector(unittest.TestCase):
    def test_edit(self):
        new = edit(sample, "boot.systemd", "true")
        self.assertIn(b"untouched\nsystemd=true\n[network]", new)
        self.assertEqual(edit(new, "boot.systemd", "default"), sample)
        self.assertEqual(parse(new)["values"]["network.generateResolvConf"], "false")
        for key, value in (("boot.command", "true"), ("boot.systemd", "true\ncommand=x")):
            with self.assertRaises(ValueError):
                edit(sample, key, value)

    @unittest.skipUnless(os.name == "posix", "Linux file modes")
    def test_config(self):
        with tempfile.TemporaryDirectory() as folder:
            f = Path(folder)/"wsl.conf"
            f.write_bytes(sample)
            digest = hashlib.sha256(sample).hexdigest()
            args = ["boot.systemd", "true", digest]
            result = config(args, f)
            self.assertEqual(result["values"]["boot.systemd"], "true")
            bak = f.with_name(f.name+".pulse-"+digest[:12])
            self.assertEqual(bak.read_bytes(), sample)
            self.assertEqual(bak.stat().st_mode & 0o777, 0o600)
            with self.assertRaisesRegex(ValueError, "stale"):
                config(args, f)
            link = f.with_name("link")
            link.symlink_to(f)
            with self.assertRaisesRegex(ValueError, "path"):
                config([], link)

    @unittest.skipUnless(os.name == "posix", "Linux folders and du")
    def test_directory_actions(self):
        edit_folder = probe["edit_folder"]
        with tempfile.TemporaryDirectory() as tmp:
            home = Path(tmp)/"user"
            home.mkdir()
            edit_folder("mkdir", str(home), "Тестовая папка", home)
            child = home/"Тестовая папка"
            (child/"file").write_bytes(b"x"*8192)
            result = probe["usage"](str(home))
            self.assertEqual(len(result["directories"]), 2)
            self.assertEqual(result["directories"][1][0], str(child))
            self.assertTrue(result["directories"][1][3].startswith("drwx"))
            self.assertGreater(result["directories"][1][1], 0)
            with self.assertRaises(OSError):
                edit_folder("rmdir", str(home), child.name, home)
            (home/"shortcut").symlink_to(tmp)
            for path in [tmp, str(home/".."), str(home/"shortcut")]:
                with self.assertRaises((ValueError, OSError)):
                    edit_folder("mkdir", path, "rejected", home)
            self.assertFalse((Path(tmp)/"rejected").exists())
            (child/"file").unlink()
            edit_folder("rmdir", str(home), child.name, home)
            self.assertFalse(child.exists())

    @unittest.skipUnless(os.name == "posix", "Linux permission bits")
    def test_host_records(self):
        hosts = probe["hosts"]
        with tempfile.TemporaryDirectory() as tmp:
            f = Path(tmp)/"hosts"
            original = b"# keep\n127.0.0.1 localhost app.local\n"
            f.write_bytes(original)
            cmd = dict(name="example.test", ip="::1", action="add", revision=hosts({}, f)["revision"])
            self.assertTrue(hosts(cmd, f)["entries"][-1][2])
            with self.assertRaises(ValueError):
                hosts(cmd, f)
            cmd.update(action="remove", revision=hosts({}, f)["revision"])
            with self.assertRaises(ValueError):
                hosts(dict(cmd, name="app.local", ip="127.0.0.1"), f)
            for name in ("bad\nname", "a..b", "localhost"):
                with self.assertRaises(ValueError):
                    hosts(dict(cmd, name=name, action="add"), f)
            hosts(cmd, f)
            self.assertEqual(f.read_bytes(), original)
            self.assertEqual(f.with_name("hosts.pulse-"+hashlib.sha256(original).hexdigest()[:12]).read_bytes(), original)

    @unittest.skipUnless(os.name == "posix", "Linux streaming du")
    def test_progress_cancel(self):
        with tempfile.TemporaryDirectory() as tmp:
            (Path(tmp)/"child").mkdir()
            # Simulate a slow directory with a completed child and no total yet.
            real = probe["subprocess"].Popen
            program = r"import sys,time; print('2048\t'+sys.argv[1]+'/child\0',end='',flush=True);time.sleep(8)"
            r, w = os.pipe()
            class Sink(io.StringIO):
                def flush(self):
                    os.write(w, b"stop")
            sink = Sink()
            try:
                def fake(*args, **kw):
                    return real([sys.executable, "-c", program, tmp], **kw)
                with patch.object(probe["subprocess"], "Popen", side_effect=fake), contextlib.redirect_stdout(sink):
                    result = probe["usage"](tmp, True, r)
                update = json.loads(sink.getvalue().splitlines()[0][1:])
                self.assertEqual(update["scanned"], 1)
                self.assertTrue(result["cancelled"] and result["partial"])
                self.assertEqual(result["directories"][0][:2], [tmp, 2])
                self.assertTrue(result["directories"][0][4])
                self.assertFalse(result["directories"][1][4])
            finally:
                os.close(r)
                os.close(w)

    def test_readers(self):
        with patch.dict(probe["journal"].__globals__, command=lambda *a, **k: [
            "not json", json.dumps(dict(__REALTIME_TIMESTAMP="135000", PRIORITY=3,
                                        _SYSTEMD_UNIT="app.service", MESSAGE="test"))]):
            self.assertEqual(probe["journal"](True)["events"], [[135, 3, "app.service", "test"]])
        with self.assertRaises(ValueError):
            probe["package_files"]("--bad-flag")
        with patch.object(probe["shutil"], "which", return_value="dpkg-query"), \
                patch.dict(probe["packages"].__globals__, command=lambda *a, **k: [
                "hi \theld\t1.1\t2048", "rc \told\t2.0\t3000", "ii \tapp\t1.2\t1024"]):
            self.assertEqual(probe["packages"]()["packages"], [["held", "1.1", 2], ["app", "1.2", 1]])

    @unittest.skipUnless(Path("/proc/self/io").is_file(), "Linux procfs")
    def test_io(self):
        row = probe["process_io"]()["io"][str(os.getpid())]
        self.assertEqual(len(row), 3)
        self.assertGreaterEqual(min(row[1:]), 0)


if __name__ == "__main__":
    unittest.main()
