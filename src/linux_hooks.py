"""Small, isolated WSL helper. Own a single tagged hook per facility, never replace unrelated commands."""
import hashlib
import os
from pathlib import Path
import re
import stat
import subprocess
import sys
import tempfile

MARK = "# WSL Pulse managed job"
SCRIPT = re.compile(r"/[A-Za-z0-9_./-]{1,300}\Z")


def ensure(ok):
    if not ok:
        raise ValueError("Unsupported or changed configuration")


def valid_path(s):
    return bool(SCRIPT.fullmatch(s)) and ".." not in Path(s).parts and not s.startswith("//")


def render(old, kind, path, schedule):
    ensure(len(old) < 65536 and "\0" not in old and (not path or valid_path(path)))
    lines = old.splitlines(keepends=True)
    nl = "\r\n" if "\r\n" in old else "\n"
    if kind == "cron":
        matches = [i for i, line in enumerate(lines) if line.rstrip().endswith(MARK)]
        ensure(len(matches) <= 1)
        if matches:
            del lines[matches[0]]
        if path:
            ensure(schedule in ("@reboot", "@hourly", "@daily", "@weekly"))
            lines.append(("" if not lines or lines[-1].endswith("\n") else nl)
                         + schedule + " /bin/sh " + path + " " + MARK + nl)
        return "".join(lines)
    ensure(kind == "boot")
    sections = [i for i, line in enumerate(lines) if line.strip().startswith("[")]
    boot = [i for i in sections if lines[i].strip().lower() == "[boot]"]
    ensure(len(boot) <= 1 and not any(re.match(r"^\s*\[\s*boot\b", lines[i], re.I)
                                      and i not in boot for i in sections))
    if not boot:
        if not path:
            return old
        lines.append(("" if not lines or lines[-1].endswith("\n") else nl) + "[boot]" + nl)
        begin = len(lines)
    else:
        begin = boot[0] + 1
    end = next((i for i in sections if i >= begin), len(lines))
    commands = [i for i in range(begin, end) if re.match(r"^\s*command\s*=", lines[i], re.I)]
    if commands:
        i = commands[0]
        ensure(len(commands) == 1 and i > begin and lines[i - 1].strip() == MARK
               and lines[i].startswith("command=/bin/sh /usr/local/sbin/"))
        del lines[i - 1:i + 1]
    if path:
        ensure(re.fullmatch(r"/usr/local/sbin/[A-Za-z0-9_-]+\.sh", path))
        if begin and not lines[begin-1].endswith("\n"):
            lines[begin-1] += nl
        lines[begin:begin] = [MARK + nl, "command=/bin/sh " + path + nl]
    return "".join(lines)


def safe_root(p):
    for obj in [p, *p.parents]:
        meta = obj.lstat()
        ensure(meta.st_uid == 0 and not meta.st_mode & 0o022 and not obj.is_symlink())
    ensure(p.is_file() and p.stat().st_nlink == 1)


def cron_read():
    r = subprocess.run(["/usr/bin/crontab", "-l"], capture_output=True, env={**os.environ, "LC_ALL": "C"})
    if r.returncode:
        ensure(r.returncode == 1 and r.stderr.startswith(b"no crontab for "))
        return ""
    return r.stdout.decode("utf8")


def apply(kind, path, schedule):
    if path == "-":
        path = ""
    if path:
        ensure(valid_path(path) and Path(path).is_file())
    if kind == "cron":
        old = cron_read()
        new = render(old, kind, path, schedule)
        if new == old:
            return
        ensure(old == cron_read())
        subprocess.run(["/usr/bin/crontab", "-"], input=new.encode(), check=True)
        return
    ensure(kind == "boot")
    cfg = Path("/etc/wsl.conf")
    if path:
        safe_root(Path(path))
    if cfg.exists():
        safe_root(cfg)
    ensure(not cfg.is_symlink())
    old = cfg.read_bytes() if cfg.exists() else b""
    new = render(old.decode("utf8"), kind, path, schedule).encode()
    if old == new:
        return
    if old:
        backup = Path("/etc/wsl.conf.pulse-" + hashlib.sha256(old).hexdigest()[:16])
        if not backup.exists():
            with backup.open("xb") as f:
                os.fchmod(f.fileno(), 0o600)
                f.write(old)
        safe_root(backup)
        ensure(backup.read_bytes() == old)
    with tempfile.NamedTemporaryFile(dir="/etc", delete=False) as f:
        try:
            os.fchmod(f.fileno(), stat.S_IMODE(cfg.stat().st_mode) if cfg.exists() else 0o644)
            f.write(new)
            f.flush()
            os.fsync(f.fileno())
            ensure((cfg.read_bytes() if cfg.exists() else b"") == old and not cfg.is_symlink())
            os.replace(f.name, cfg)
        finally:
            if os.path.exists(f.name):
                os.unlink(f.name)


if __name__ == "__main__":
    apply(*sys.argv[1:])
