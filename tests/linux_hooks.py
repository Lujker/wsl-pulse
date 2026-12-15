from pathlib import Path
import runpy

hooks = runpy.run_path(str(Path(__file__).resolve().parents[1] / "src" / "linux_hooks.py"))
render = hooks["render"]
original = "[boot]\nsystemd=true\n\n[user]\ndefault=test\n"
modified = render(original, "boot", "/usr/local/sbin/demo.sh", "")
assert "systemd=true" in modified
assert render(modified, "boot", "/usr/local/sbin/demo.sh", "") == modified
assert render(modified, "boot", "", "") == original
cron = "@reboot /usr/bin/test\n"
added = render(cron, "cron", "/tmp/example.sh", "@reboot")
assert render(added, "cron", "", "") == cron
assert render(added, "cron", "/tmp/example.sh", "@daily").count("# WSL Pulse") == 1
for source, kind, path in [
    ("[boot]\ncommand=echo test\n", "boot", "/usr/local/sbin/demo.sh"),
    ("[boot]\n[boot]\n", "boot", "/usr/local/sbin/demo.sh"),
    ("", "boot", "/tmp/test.sh"),
    ("", "cron", "/tmp/x;echo"),
    ("", "cron", "/tmp/../x"),
]:
    try:
        render(source, kind, path, "@reboot")
    except ValueError:
        continue
    raise AssertionError("unprotected source or invalid script")
print("Boot and cron fixture tests passed")
