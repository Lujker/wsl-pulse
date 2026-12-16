"""Fixed, on-demand WSL inventory. No command shell or interpolated commands."""
import configparser
import hashlib
import json
import os
import re
import shutil
import stat
import subprocess
import sys
import tempfile
from pathlib import Path

ENV = dict(PATH="/usr/sbin:/usr/bin:/sbin:/bin", LC_ALL="C", SYSTEMD_COLORS="0")
OPTIONS = ("boot.systemd", "automount.enabled", "network.generateResolvConf", "network.generateHosts",
           "interop.enabled", "interop.appendWindowsPath")


def command(*args, timeout=4):
    try:
        p = subprocess.run(args, stdin=subprocess.DEVNULL, stdout=subprocess.PIPE,
                           stderr=subprocess.DEVNULL, timeout=timeout, env=ENV)
        return p.stdout.decode("utf8", "replace").splitlines() if not p.returncode else None
    except (OSError, subprocess.TimeoutExpired):
        return None


def process_io():
    stats = {}
    for directory in Path("/proc").iterdir():
        if not directory.name.isdigit():
            continue
        try:
            name = (directory/"comm").read_text().rstrip()
            counts = dict(s.split(": ", 1) for s in (directory/"io").read_text().splitlines())
            stats[directory.name] = [name, int(counts["read_bytes"]), int(counts["write_bytes"])]
        except (OSError, KeyError, ValueError):
            continue
        if len(stats) >= 3000:
            break
    return dict(io=stats)


def network():
    devices = []
    for line in Path("/proc/net/dev").read_text().splitlines()[2:]:
        name, values = line.split(":", 1)
        fields = values.split()
        devices.append([name.strip(), int(fields[0]), int(fields[8]), int(fields[2]), int(fields[10])])
    sockets = []
    for mode in ("-lntup", "-ntup"):
        lines = command("ss", "-H", mode)
        if lines is None:
            continue
        for line in lines[:500]:
            fields = line.split(None, 6)
            if len(fields) < 6:
                continue
            proc = re.search(r'"([^"]+)",pid=(\d+)', line)
            sockets.append([fields[0], fields[1], fields[4], fields[5],
                            proc[1] if proc else "", int(proc[2]) if proc else 0])
    dns = []
    try:
        dns = [x.split()[1] for x in Path("/etc/resolv.conf").read_text().splitlines()
               if x.startswith("nameserver ") and len(x.split()) > 1]
    except OSError:
        pass
    return dict(devices=devices, sockets=sockets, dns=dns, routes=command("ip", "route") or [],
                addresses=command("ip", "-brief", "address") or [])


def journal(boot):
    args = ["journalctl", "--quiet", "--no-pager", "-r", "-o", "json", "-n", "350",
            "--output-fields=MESSAGE,PRIORITY,_SYSTEMD_UNIT,_SYSTEMD_USER_UNIT,SYSLOG_IDENTIFIER"]
    rows = []
    events = command(*(args + (["-b"] if boot else [])), timeout=8)
    if events is None:
        raise RuntimeError("journal")
    for event in events:
        try:
            e = json.loads(event)
            src = e.get("_SYSTEMD_USER_UNIT") or e.get("_SYSTEMD_UNIT") or e.get("SYSLOG_IDENTIFIER")
            rows.append([int(e["__REALTIME_TIMESTAMP"]) // 1000, int(e.get("PRIORITY", 6)),
                         str(src or "system")[:128], str(e.get("MESSAGE", ""))[:720]])
        except (ValueError, KeyError, TypeError):
            continue
    return dict(events=rows)


def packages():
    if shutil.which("dpkg-query", path=ENV["PATH"]):
        system = "deb"
        data = command("dpkg-query", "-W", "-f", r"${db:Status-Abbrev}\t${binary:Package}\t${Version}\t${Installed-Size}\n", timeout=12)
        items = [x.split("\t")[1:] for x in data or [] if x[1:2] == "i"]
    else:
        system = "rpm"
        data = command("rpm", "-qa", "--qf", r"%{NAME}\t%{VERSION}-%{RELEASE}\t%{SIZE}\n", timeout=12)
        items = [x.split("\t") for x in data or []]
    if data is None:
        raise RuntimeError("packages")
    rows = [[x[0], x[1], round(int(x[2] or 0)/(1024 if system == "deb" else 1048576), 2)]
            for x in items if len(x) == 3 and (not x[2] or x[2].isdigit())]
    return dict(manager=system, packages=sorted(rows, key=lambda x: -x[2])[:10000], total=len(rows))


def usage(folder="/", stream=False, input_fd=None):
    """Stream completed directory totals. Stop du on cancellation or a closed pipe."""
    import pwd
    import selectors
    import time
    path = Path(folder)
    if (not folder.startswith("/") or str(path.resolve(strict=True)) != folder or
            not path.is_dir() or path.stat().st_dev != Path("/").stat().st_dev):
        raise ValueError("directory")
    sizes, users, details = {}, {}, {}
    started = time.monotonic()
    last_report = started
    cancelled = False
    skipped = False
    final = False

    def snapshot(limit):
        # du emits a parent after its children. Until then sum only completed branches.
        totals = dict(sizes)
        for name, size in sizes.items():
            parent = name
            while parent != folder:
                parent = os.path.dirname(parent)
                if parent in sizes or not parent:
                    break
                totals[parent] = totals.get(parent, 0) + size
        totals.setdefault(folder, 0)
        order = sorted(totals, key=lambda x: (x.count("/") if x != "/" else 0, -totals[x], x))
        rows = []
        for name in order[:limit]:
            try:
                if name not in details:
                    meta = os.lstat(name)
                    if not stat.S_ISDIR(meta.st_mode):
                        continue
                    uid = meta.st_uid
                    if uid not in users:
                        try:
                            users[uid] = pwd.getpwuid(uid).pw_name
                        except KeyError:
                            users[uid] = str(uid)
                    details[name] = [users[uid], stat.filemode(meta.st_mode),
                                     hashlib.sha256(f"{meta.st_dev}:{meta.st_ino}:{meta.st_ctime_ns}".encode()).hexdigest()]
                rows.append([name, totals[name], *details[name][:2], name not in sizes, details[name][2]])
            except OSError:
                continue
        return dict(folder=folder, directories=rows, partial=skipped or len(order) > len(rows) or not final,
                    scanned=len(sizes), seconds=int(time.monotonic()-started), cancelled=cancelled)

    with subprocess.Popen(["du", "-x", "-k", "--null", "--max-depth=4", "--", folder],
                          stdout=subprocess.PIPE, stderr=subprocess.DEVNULL,
                          stdin=subprocess.DEVNULL, env=ENV) as proc, selectors.DefaultSelector() as sel:
        sel.register(proc.stdout, selectors.EVENT_READ)
        pending = b""
        try:
            if input_fd is not None:
                try:
                    sel.register(input_fd, selectors.EVENT_READ)
                except OSError:
                    pass
            finished = False
            while not finished and not cancelled:
                for key, _ in sel.select(1):
                    if key.fd == input_fd:
                        cancelled = True
                        break
                    chunk = os.read(proc.stdout.fileno(), 65536)
                    if not chunk:
                        finished = True
                        break
                    records = (pending+chunk).split(b"\0")
                    pending = records.pop()
                    for entry in records:
                        n, _, raw = entry.partition(b"\t")
                        if not n.isdigit() or len(raw) > 1024:
                            skipped = True
                            continue
                        try:
                            name = raw.decode("utf8")
                        except UnicodeDecodeError:
                            skipped = True
                            continue
                        if any(ord(c) < 32 for c in name):
                            skipped = True
                            continue
                        sizes[name] = int(n)/1024
                if stream and time.monotonic()-last_report >= 1.5 and not finished:
                    print("~"+json.dumps(snapshot(260), ensure_ascii=False), flush=True)
                    last_report = time.monotonic()
        finally:
            if not finished and proc.poll() is None:
                proc.terminate()
            proc.wait()
    if not cancelled and not sizes:
        raise RuntimeError("disk")
    final = proc.returncode == 0 and not cancelled
    return snapshot(2200)

def edit_folder(action, folder, name, home=None):
    if home is None:
        if os.geteuid() == 0:
            raise ValueError("root")
        home = Path.home()
    if (not name or name in (".", "..") or "/" in name or len(name.encode()) > 255
            or any(ord(c) < 32 for c in name) or not home.is_absolute() or home.resolve() != home):
        raise ValueError("folder")
    relative = Path(folder).relative_to(home)
    if ".." in relative.parts:
        raise ValueError("path")
    flags = os.O_RDONLY | os.O_DIRECTORY | os.O_NOFOLLOW
    fd = os.open(home, flags)
    try:
        device = os.fstat(fd).st_dev
        for part in relative.parts:
            child = os.open(part, flags, dir_fd=fd)
            os.close(fd)
            fd = child
            if os.fstat(fd).st_dev != device:
                raise ValueError("mount")
        if action == "mkdir":
            os.mkdir(name, 0o750, dir_fd=fd)
        elif action == "rmdir":
            os.rmdir(name, dir_fd=fd)
        else:
            raise ValueError("action")
        return dict(changed=action, folder=str(Path(folder)/name))
    finally:
        os.close(fd)


def package_files(name):
    if not re.fullmatch(r"[a-zA-Z0-9][a-zA-Z0-9.+:_~-]{0,199}", name):
        raise ValueError("package")
    data = command("dpkg-query", "-L", name) if shutil.which("dpkg-query", path=ENV["PATH"]) else command("rpm", "-ql", name)
    if data is None:
        raise RuntimeError("files")
    return dict(package=name, total=len(data), files=[x[:500] for x in data[:1000]])


def hosts(fields, path=Path("/etc/hosts")):
    import ipaddress
    if path.is_symlink() or not path.is_file() or path.stat().st_size > 65536:
        raise ValueError("hosts")
    raw = path.read_bytes()
    text = raw.decode()
    revision = hashlib.sha256(raw).hexdigest()
    lines = text.splitlines(True)
    rows = []
    marker = " # WSL Pulse"
    for i, line in enumerate(lines):
        parts = line.partition("#")[0].split()
        for alias in parts[1:]:
            rows.append([parts[0], alias, len(parts) == 2 and line.rstrip().endswith(marker), i])
    if not fields:
        return dict(entries=rows, revision=revision)
    if fields["revision"] != revision or path.stat().st_uid != os.geteuid():
        raise ValueError("conflict")
    name = fields["name"].lower()
    addr = str(ipaddress.ip_address(fields["ip"]))
    if ("%" in addr or len(name) > 253 or name in ("localhost", "localhost.localdomain")
            or not all(re.fullmatch(r"[a-z0-9](?:[a-z0-9-]{0,61}[a-z0-9])?", part) for part in name.split("."))):
        raise ValueError("alias")
    matching = [r for r in rows if r[1].lower() == name]
    if fields["action"] == "add" and not matching:
        text += ("" if text.endswith("\n") else "\n")+addr+"\t"+name+marker+"\n"
    elif fields["action"] == "remove" and len(matching) == 1 and matching[0][2] and matching[0][0] == addr:
        del lines[matching[0][3]]
        text = "".join(lines)
    else:
        raise ValueError("duplicate or protected")
    if len(text.encode()) > 65536:
        raise ValueError("size")
    replace_config(path, raw, text.encode(), revision)
    return hosts({}, path)


def inspect_data(args):
    opts = json.loads(bytes.fromhex(args[1]).decode()) if len(args) > 1 else {}
    if args[0] == "disk":
        return usage(opts.get("folder", "/"), True, sys.stdin.fileno())
    if args[0] == "folder":
        return edit_folder(opts["action"], opts["folder"], opts["name"])
    if args[0] == "files":
        return package_files(opts["name"])
    return hosts(opts)

def parse_config(raw):
    cfg = configparser.ConfigParser(interpolation=None)
    cfg.read_string(raw.decode("utf-8-sig"))
    result = {}
    for key in OPTIONS:
        section, item = key.split(".")
        val = cfg.get(section, item, fallback="").lower()
        if val in ("true", "false"):
            result[key] = val
    return dict(values=result, revision=hashlib.sha256(raw).hexdigest())


def edit_config(raw, key, value):
    if key not in OPTIONS or value not in ("true", "false", "default"):
        raise ValueError("setting")
    section, item = key.split(".")
    lines = raw.decode("utf-8-sig").splitlines(True)
    begin = end = pos = None
    for i, line in enumerate(lines):
        match = re.match(r"^\s*\[([^]]+)\]", line)
        if match:
            if begin is not None:
                end = i
                break
            if match[1] == section:
                begin = i + 1
        elif begin is not None and re.match(r"^\s*"+item+r"\s*=", line, re.I):
            pos = i
    entry = "" if value == "default" else item+"="+value+"\n"
    if pos is not None:
        lines[pos] = entry
    elif entry:
        if lines and not lines[-1].endswith("\n"):
            lines[-1] += "\n"
        if begin is None:
            lines.append("["+section+"]\n")
        lines.insert(end if end is not None else len(lines), entry)
    updated = "".join(lines).encode()
    if parse_config(updated)["values"].get(key, "default") != value:
        raise ValueError("verify")
    return updated


def config(args, path=Path("/etc/wsl.conf")):
    if path.is_symlink() or (path.exists() and (not path.is_file() or path.stat().st_size > 65536)):
        raise ValueError("path")
    raw = path.read_bytes() if path.exists() else b""
    state = parse_config(raw)
    if not args:
        return state
    key, value, revision = args
    if state["revision"] != revision:
        raise ValueError("stale")
    new = edit_config(raw, key, value)
    if path.exists() and path.stat().st_uid != os.geteuid():
        raise ValueError("owner")
    replace_config(path, raw, new, revision)
    return parse_config(path.read_bytes())


def replace_config(path, raw, new, revision):
    mode = stat.S_IMODE(path.stat().st_mode) if path.exists() else 0o644
    if raw:
        backup = path.with_name(path.name+".pulse-"+revision[:12])
        if not backup.exists():
            with backup.open("xb") as f:
                os.fchmod(f.fileno(), 0o600)
                f.write(raw)
        if backup.is_symlink() or backup.read_bytes() != raw:
            raise ValueError("backup")
    with tempfile.NamedTemporaryFile(dir=path.parent, delete=False) as f:
        f.write(new)
        f.flush()
        os.fchmod(f.fileno(), mode & 0o777)
        os.fsync(f.fileno())
    try:
        if (path.read_bytes() if path.exists() else b"") != raw:
            raise ValueError("conflict")
        os.replace(f.name, path)
    finally:
        if os.path.exists(f.name):
            os.unlink(f.name)


def main(args):
    readers = {"io": process_io, "net": network, "journal": lambda: journal(True), "allLogs": lambda: journal(False),
               "packages": packages, "config": lambda: config(args[1:])}
    try:
        result = inspect_data(args) if args[0] in ("folder", "disk", "files", "hosts") else readers[args[0]]()
        print(json.dumps(result, ensure_ascii=False))
    except subprocess.TimeoutExpired:
        print('{"error":"timeout"}')
    except (KeyError, OSError, ValueError, RuntimeError, configparser.Error):
        print('{"error":"unavailable"}')


if __name__ == "__main__":
    main(sys.argv[1:])
