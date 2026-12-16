"""WSL storage actions. No shell, no user-supplied commands, no mount traversal."""
import hashlib
import json
import os
import pwd
import re
import shutil
import stat
import subprocess
import sys
import time
from contextlib import contextmanager
from pathlib import Path

ENV = dict(PATH="/usr/sbin:/usr/bin:/sbin:/bin", LC_ALL="C", SYSTEMD_COLORS="0")
FLAGS = os.O_RDONLY | os.O_DIRECTORY | os.O_NOFOLLOW
EXCLUDED = {"proc", "dev", "sys", "run", "mnt"}
PROTECTED = {"bin", "boot", "etc", "home", "lib", "lib32", "lib64", "opt", "root",
             "sbin", "srv", "tmp", "usr", "var", "lost+found", "media"}


def require(ok):
    if not ok:
        raise ValueError("invalid or changed path")


def clean_name(name):
    return name not in ("", ".", "..") and "/" not in name and not re.search(
        r"[\x00-\x1f\x7f\u202a-\u202e\u2066-\u2069\ud800-\udfff]", name)


def parts(path):
    if path == "/":
        return []
    items = path.split("/")
    require(items[0] == "" and items[1] not in EXCLUDED and all(map(clean_name, items[1:])))
    return items[1:]


def mount(fd):
    for line in Path("/proc/self/fdinfo", str(fd)).read_text().splitlines():
        if line.startswith("mnt_id:"):
            return int(line.split()[1])
    raise ValueError("mount")


@contextmanager
def child(parent, name, volume, flags=FLAGS):
    fd = os.open(name, flags, dir_fd=parent)
    try:
        require(mount(fd) == volume)
        yield fd
    finally:
        os.close(fd)


@contextmanager
def directory(items):
    fd = os.open("/", FLAGS)
    try:
        volume = mount(fd)
        for part in items:
            with child(fd, part, volume) as nxt:
                os.close(fd)
                fd = os.dup(nxt)
        yield fd, volume
    finally:
        os.close(fd)


def stamp(st):
    return hashlib.sha256(f"{st.st_dev}:{st.st_ino}:{st.st_ctime_ns}".encode()).hexdigest()


def browse(folder, offset):
    items = parts(folder)
    require(0 <= offset <= 10000000)
    with directory(items) as (fd, volume):
        entries = []
        skipped = 0
        with os.scandir(fd) as scan:
            for entry in scan:
                name = entry.name
                if (not clean_name(name) or not items and name in EXCLUDED or
                        len(os.fsencode(folder)) + len(os.fsencode(name)) + 1 > 1024):
                    skipped += 1
                    continue
                try:
                    entries.append((not entry.is_dir(follow_symlinks=False), name))
                except OSError:
                    skipped += 1
        entries.sort(key=lambda t: (t[0], t[1].casefold(), t[1]))
        rows = []
        users = {}
        for _, name in entries[offset:offset+300]:
            try:
                with child(fd, name, volume, os.O_PATH | os.O_NOFOLLOW) as obj:
                    st = os.fstat(obj)
                uid = st.st_uid
                if uid not in users:
                    try:
                        users[uid] = pwd.getpwuid(uid).pw_name
                    except KeyError:
                        users[uid] = str(uid)
                directory_entry = stat.S_ISDIR(st.st_mode)
                writable = (items or name not in PROTECTED) and (
                    directory_entry or stat.S_ISREG(st.st_mode) or stat.S_ISLNK(st.st_mode))
                rows.append([os.path.join(folder, name), None if directory_entry else st.st_size / 1048576,
                             users[uid], stat.filemode(st.st_mode), False, stamp(st) if writable else ""])
            except (OSError, ValueError):
                skipped += 1
        return dict(folder=folder, entries=rows, offset=offset, skipped=skipped,
                    more=offset+300 if offset+300 < len(entries) else 0)


def walk(parent, name, volume, remove, expected=None):
    # Pin each object and verify mount identity even for bind-mounted files.
    with child(parent, name, volume, os.O_PATH | os.O_NOFOLLOW) as obj:
        st = os.fstat(obj)
        require(expected is None or stamp(st) == expected)
        is_dir = stat.S_ISDIR(st.st_mode)
        if is_dir:
            with child(parent, name, volume) as fd:
                require(os.path.samestat(st, os.fstat(fd)))
                for item in os.listdir(fd):
                    walk(fd, item, volume, remove)
        if remove:
            require(os.path.samestat(st, os.stat(name, dir_fd=parent, follow_symlinks=False)))
            (os.rmdir if is_dir else os.unlink)(name, dir_fd=parent)


def erase(path, token, confirm):
    items = parts(path)
    require(items and items[-1] == confirm and (len(items) > 1 or items[0] not in PROTECTED))
    with directory(items[:-1]) as (fd, volume):
        # Preflight the complete tree before removing the first file.
        walk(fd, items[-1], volume, False, token)
        walk(fd, items[-1], volume, True, token)
    return dict(removed=path)


PACKAGES = (
    ("apt", "/var/cache/apt/archives", ["apt-get", "clean"]),
    ("dnf", "/var/cache/dnf", ["dnf", "clean", "packages"]),
    ("zypper", "/var/cache/zypp/packages", ["zypper", "clean", "--packages"]),
)
LOG_PATTERN = re.compile(r"(?:syslog|kern\.log|daemon\.log|messages|user\.log|debug)\.\d+\.gz$")
AGE = 14 * 86400


def rotated(fd, remove=False):
    size = 0
    for name in os.listdir(fd):
        if not LOG_PATTERN.fullmatch(name):
            continue
        meta = os.stat(name, dir_fd=fd, follow_symlinks=False)
        if stat.S_ISREG(meta.st_mode) and meta.st_mtime < time.time()-AGE:
            size += meta.st_blocks * 512
            if remove:
                os.unlink(name, dir_fd=fd)
    return size / 1048576


def measure(path):
    data = subprocess.run(["du", "-skx", "--", path], stdout=subprocess.PIPE,
                          stderr=subprocess.DEVNULL, env=ENV, timeout=30, check=True)
    return int(data.stdout.split()[0])/1024


def cache(action):
    selected = set(action.split(",")) if action else set()
    require(action == "recommended" or selected <= {"journal", "rotated", "apt", "dnf", "zypper"})
    rows = []
    kinds = list(PACKAGES) + [
        ("journal", "/var/log/journal", ["journalctl", "--vacuum-time=14d"]),
        ("rotated", "/var/log", None)]
    for key, path, command in kinds:
        if not os.path.isdir(path) or command and not shutil.which(command[0], path=ENV["PATH"]):
            continue
        item = dict(key=key, path=path)
        rows.append(item)
        try:
            with directory(parts(path)) as (fd, _):
                item["size"] = measure(path) if command else rotated(fd)
                if action == "recommended" or key in selected:
                    if command:
                        subprocess.run(command, env=ENV, stdin=subprocess.DEVNULL,
                                       stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, check=True)
                    else:
                        rotated(fd, True)
                    item["after"] = measure(path) if command else rotated(fd)
        except (ValueError, OSError, subprocess.SubprocessError):
            item["failed"] = True
    require(not action or any(action == "recommended" or row["key"] in selected for row in rows))
    # Keep the existing Pacman inventory without discarding rollback packages.
    pacman = "/var/cache/pacman/pkg"
    if os.path.isdir(pacman):
        try:
            with directory(parts(pacman)):
                rows.append(dict(key="pacman", path=pacman, size=measure(pacman), readOnly=True))
        except (ValueError, OSError, subprocess.SubprocessError):
            rows.append(dict(key="pacman", path=pacman, failed=True, readOnly=True))
    return dict(items=rows, cleaned=action)


def details(path, preview=False):
    import grp
    names = parts(path)
    with directory(names[:-1]) as (fd, volume):
        name = names[-1] if names else "."
        with child(fd, name, volume, os.O_PATH | os.O_NOFOLLOW) as obj:
            st = os.fstat(obj)
            out = dict(path=path, uid=st.st_uid, gid=st.st_gid, mode=stat.filemode(st.st_mode),
                       permissions=oct(stat.S_IMODE(st.st_mode)), inode=st.st_ino, links=st.st_nlink,
                       modified=st.st_mtime, metadata=st.st_ctime, accessed=st.st_atime,
                       bytes=st.st_size, allocated=st.st_blocks*512, revision=stamp(st))
            try:
                out["owner"] = pwd.getpwuid(st.st_uid).pw_name
            except KeyError:
                pass
            try:
                out["group"] = grp.getgrgid(st.st_gid).gr_name
            except KeyError:
                pass
            if stat.S_ISDIR(st.st_mode):
                with child(fd, name, volume) as sub, os.scandir(sub) as scan:
                    dirs = files = links = 0
                    for item in scan:
                        if item.is_symlink():
                            links += 1
                        elif item.is_dir(follow_symlinks=False):
                            dirs += 1
                        else:
                            files += 1
                    out.update(dirs=dirs, files=files, symlinks=links)
            elif stat.S_ISLNK(st.st_mode):
                out["target"] = os.readlink(name, dir_fd=fd)
            elif preview and stat.S_ISREG(st.st_mode):
                with child(fd, name, volume, os.O_RDONLY | os.O_NOFOLLOW | os.O_NONBLOCK) as src:
                    require(os.path.samestat(st, os.fstat(src)))
                    chunk = os.read(src, 65536)
                    if b"\0" in chunk:
                        out["binary"] = True
                    else:
                        out.update(text=chunk.decode("utf-8-sig", "replace"), truncated=st.st_size > len(chunk))
            return out


def copy_item(parent, name, dest, new, volume, target_vol, expected=None):
    with child(parent, name, volume, os.O_PATH | os.O_NOFOLLOW) as obj:
        meta = os.fstat(obj)
        require(not expected or stamp(meta) == expected)
        if stat.S_ISDIR(meta.st_mode):
            with child(parent, name, volume) as source:
                require(os.path.samestat(meta, os.fstat(source)))
                os.mkdir(new, 0o700, dir_fd=dest)
                with child(dest, new, target_vol) as target:
                    for part in os.listdir(source):
                        copy_item(source, part, target, part, volume, target_vol)
        elif stat.S_ISREG(meta.st_mode):
            with child(parent, name, volume, os.O_NOFOLLOW | os.O_RDONLY | os.O_NONBLOCK) as src:
                require(os.path.samestat(meta, os.fstat(src)))
                flags = os.O_WRONLY | os.O_CREAT | os.O_EXCL | os.O_NOFOLLOW
                mode = 0o700 if meta.st_mode & stat.S_IXUSR else 0o600
                with os.fdopen(os.open(new, flags, mode, dir_fd=dest), "wb") as target:
                    with os.fdopen(os.dup(src), "rb") as source:
                        shutil.copyfileobj(source, target, 256*1024)
        else:
            raise ValueError("links and special files cannot be copied")


def rename_new(src, name, dest, new):
    # Atomic RENAME_NOREPLACE prevents an intervening file from being overwritten.
    import ctypes
    libc = ctypes.CDLL(None, use_errno=True)
    require(hasattr(libc, "renameat2"))
    if libc.renameat2(src, os.fsencode(name), dest, os.fsencode(new), 1):
        err = ctypes.get_errno()
        raise OSError(err, os.strerror(err))


@contextmanager
def staging(target, volume, name):
    """Only publish a copy once the complete tree is present. Never overwrite."""
    import secrets
    try:
        os.stat(name, dir_fd=target, follow_symlinks=False)
    except FileNotFoundError:
        pass
    else:
        raise FileExistsError(name)
    temp = ".pulse-copy-" + secrets.token_hex(16)
    os.mkdir(temp, 0o700, dir_fd=target)
    with child(target, temp, volume) as fd:
        try:
            yield fd
            rename_new(fd, "item", target, name)
        finally:
            # No traversal of unknown siblings, mounts, or symlink targets on failure.
            if "item" in os.listdir(fd):
                walk(fd, "item", volume, True)
            if os.path.samestat(os.fstat(fd), os.stat(temp, dir_fd=target, follow_symlinks=False)):
                os.rmdir(temp, dir_fd=target)


def transfer(data):
    action = data["action"]
    dest = parts(data["destination"])
    new = data["name"]
    require(clean_name(new) and len(os.fsencode(new)) <= 255)
    with directory(dest) as (target, target_vol):
        if action == "mkdir":
            os.mkdir(new, 0o755, dir_fd=target)
        else:
            if action == "import":
                win = data["source"]
                require(re.fullmatch(r"[a-zA-Z]:\\[^\r\n\0]+", win) and win.split("\\")[-1] == new)
                path = subprocess.check_output(["wslpath", "-a", "-u", win], env=ENV, timeout=8).decode().rstrip("\r\n")
                require(path.startswith("/") and os.path.realpath(path) == path and os.path.basename(path) == new)
                with os.fdopen(os.open(path, os.O_RDONLY | os.O_NOFOLLOW | os.O_NONBLOCK), "rb") as source:
                    require(stat.S_ISREG(os.fstat(source.fileno()).st_mode))
                    flags = os.O_WRONLY | os.O_CREAT | os.O_EXCL | os.O_NOFOLLOW
                    with staging(target, target_vol, new) as stage:
                        with os.fdopen(os.open("item", flags, 0o600, dir_fd=stage), "wb") as out:
                            shutil.copyfileobj(source, out, 256*1024)
            else:
                require(action in ("copy", "move", "rename"))
                src = parts(data["folder"])
                require(src and (len(src)>1 or src[0] not in PROTECTED) and dest[:len(src)] != src)
                require(action != "rename" or src[:-1] == dest)
                with directory(src[:-1]) as (fd, volume):
                    token = data["revision"]
                    require(token and stamp(os.stat(src[-1], dir_fd=fd, follow_symlinks=False)) == token)
                    if action == "copy":
                        with staging(target, target_vol, new) as stage:
                            copy_item(fd, src[-1], stage, "item", volume, target_vol, token)
                    else:
                        with child(fd, src[-1], volume, os.O_PATH | os.O_NOFOLLOW) as obj:
                            require(stamp(os.fstat(obj)) == token)
                            rename_new(fd, src[-1], target, new)
    return dict(changed=action, source=data.get("folder"), folder=os.path.join(data["destination"], new))


def main(op, data):
    if op == "fileop":
        return transfer(data)
    if op in ("detail", "preview"):
        return details(data["folder"], op == "preview")
    if op == "location":
        pid = data.get("pid", "")
        path = os.readlink("/proc/"+pid+"/cwd") if pid.isdigit() else str(Path.home())
        parts(path)
        return dict(folder=path)

    if op == "browse":
        return browse(data["folder"], int(data.get("offset", "0")))
    if op == "erase":
        return erase(data["folder"], data["revision"], data["confirm"])
    if op == "cache":
        return cache(data.get("action", ""))
    raise ValueError("operation")


if __name__ == "__main__":
    try:
        result = main(sys.argv[1], json.loads(bytes.fromhex(sys.argv[2]).decode()))
        print(json.dumps(result, ensure_ascii=False).encode("utf-8", "replace").decode())
    except FileExistsError:
        print('{"error":"exists"}')
    except PermissionError:
        print('{"error":"permission"}')
    except (OSError, KeyError, ValueError, RecursionError, subprocess.SubprocessError):
        print('{"error":"unavailable"}')
