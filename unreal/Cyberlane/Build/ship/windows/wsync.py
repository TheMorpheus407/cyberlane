#!/usr/bin/env python3
"""Copies a directory tree between this workstation, a Linux host and the Windows build machine, changed files only.

Windows has no rsync. This lists both sides (path, size, time), sends the files that differ as one tar stream through
this workstation (Windows' own tar unpacks it and keeps the times), and deletes at the destination what the source no
longer has. A side without --*-host, or with the host `local`, is this workstation.

  wsync.py --src-host buildhost --src cyberlane-build/copies/ship/Cyberlane/Content \\
           --dst-host windows-pc --dst C:/cyberlane/copies/ship/unreal/Cyberlane/Content
  wsync.py --src-host windows-pc --src C:/cyberlane/copies/ship/package/Windows --dst ~/.cache/x/Windows
"""
import argparse
import base64
import os
import shlex
import subprocess
import sys
import tempfile
import threading

WINDOWS_HOSTS = set()  # known by name; else the host CYBERLANE_WIN_HOST names


def is_windows(host):
    return host in WINDOWS_HOSTS or os.environ.get("CYBERLANE_WIN_HOST") == host


def ps(host, script, stdin=None):
    """Runs PowerShell on a Windows host with the script encoded (no quoting of cmd.exe or ssh involved)."""
    script = "$ProgressPreference='SilentlyContinue'; [Console]::OutputEncoding=[Text.Encoding]::UTF8; " + script
    enc = base64.b64encode(script.encode("utf-16-le")).decode()
    cmd = ["ssh", "-o", "BatchMode=yes", host, f"powershell -NoProfile -NonInteractive -ExecutionPolicy Bypass -EncodedCommand {enc}"]
    return subprocess.run(cmd, input=stdin, capture_output=True, check=True).stdout


def listing(host, path):
    """{relative path with '/': (size, mtime in seconds)} of every file below path."""
    files = {}
    if host is None:
        path = os.path.expanduser(path)
        for root, _, names in os.walk(path, followlinks=True):
            for n in names:
                full = os.path.join(root, n)
                st = os.stat(full)
                files[os.path.relpath(full, path).replace(os.sep, "/")] = (st.st_size, st.st_mtime)
        return files
    if is_windows(host):
        out = ps(host, f"""$p = '{path.replace('/', chr(92))}'
if (Test-Path -LiteralPath $p) {{
  $n = (Resolve-Path -LiteralPath $p).Path.TrimEnd('\\').Length + 1
  $e = [DateTime]::new(1970, 1, 1, 0, 0, 0, [DateTimeKind]::Utc)
  Get-ChildItem -LiteralPath $p -Recurse -File -Force | ForEach-Object {{
    "{{0}}`t{{1}}`t{{2}}" -f $_.FullName.Substring($n).Replace('\\', '/'), $_.Length, ($_.LastWriteTimeUtc - $e).TotalSeconds.ToString([Globalization.CultureInfo]::InvariantCulture)
  }}
}}""")
    else:
        out = subprocess.run(["ssh", "-o", "BatchMode=yes", host, f"cd {shlex.quote(path)} 2>/dev/null && find -L . -type f -printf '%P\\t%s\\t%T@\\n'"],
                             capture_output=True, check=False).stdout
    for line in out.decode("utf-8", "replace").splitlines():
        parts = line.rstrip("\r").split("\t")
        if len(parts) == 3:
            files[parts[0]] = (int(parts[1]), float(parts[2]))
    return files


def same(a, b):
    return a[0] == b[0] and abs(a[1] - b[1]) < 1.5


def tar_from(host, path, names):
    """A process whose standard output is a tar of the named files below path."""
    lst = "\n".join(names) + "\n"
    if host is None:
        p = subprocess.Popen(["tar", "-C", os.path.expanduser(path), "-cf", "-", "-T", "-"], stdin=subprocess.PIPE, stdout=subprocess.PIPE)
    elif is_windows(host):
        # The list travels first as a file: the tar on the other side reads it from there.
        with tempfile.NamedTemporaryFile("w", delete=False, suffix=".lst", newline="\n") as f:
            f.write(lst)
        subprocess.run(["scp", "-q", f.name, f"{host}:C:/cyberlane/wsync.lst"], check=True)
        os.unlink(f.name)
        p = subprocess.Popen(["ssh", "-o", "BatchMode=yes", host, f"tar -cf - -C {path} -T C:/cyberlane/wsync.lst"], stdin=subprocess.DEVNULL, stdout=subprocess.PIPE)
        return p
    else:
        p = subprocess.Popen(["ssh", "-o", "BatchMode=yes", host, f"tar -C {shlex.quote(path)} -chf - -T -"], stdin=subprocess.PIPE, stdout=subprocess.PIPE)
    # From a thread of its own: the tar starts writing its archive before it has read the whole list, and nobody reads
    # the archive until the other side's tar is started; written from here, a long list blocked both for good.
    def feed():
        try:
            p.stdin.write(lst.encode())
            p.stdin.close()
        except OSError:
            pass
    threading.Thread(target=feed, daemon=True).start()
    return p


def tar_into(host, path, stdin):
    if host is None:
        os.makedirs(os.path.expanduser(path), exist_ok=True)
        return subprocess.Popen(["tar", "-C", os.path.expanduser(path), "-xf", "-"], stdin=stdin)
    if is_windows(host):
        ps(host, f"New-Item -ItemType Directory -Force -Path '{path.replace('/', chr(92))}' | Out-Null")
        return subprocess.Popen(["ssh", "-o", "BatchMode=yes", host, f"tar -xf - -C {path}"], stdin=stdin)
    subprocess.run(["ssh", "-o", "BatchMode=yes", host, f"mkdir -p {shlex.quote(path)}"], check=True)
    return subprocess.Popen(["ssh", "-o", "BatchMode=yes", host, f"tar -C {shlex.quote(path)} -xf -"], stdin=stdin)


def delete(host, path, names):
    if not names:
        return
    if host is None:
        for n in names:
            os.remove(os.path.join(os.path.expanduser(path), n))
        return
    if is_windows(host):
        root = path.replace("/", "\\")
        ps(host, "$r = '" + root + "'; foreach ($n in [Console]::In.ReadToEnd().Split(\"`n\")) { if ($n.Trim()) { Remove-Item -LiteralPath (Join-Path $r $n.Trim()) -Force } }",
           stdin="\n".join(names).encode())
        return
    subprocess.run(["ssh", "-o", "BatchMode=yes", host, f"cd {shlex.quote(path)} && xargs -d '\\n' rm -f"], input="\n".join(names).encode(), check=True)


def main():
    a = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    a.add_argument("--src-host")
    a.add_argument("--src", required=True)
    a.add_argument("--dst-host")
    a.add_argument("--dst", required=True)
    a.add_argument("--no-delete", action="store_true")
    o = a.parse_args()
    # A build machine called `local` is this workstation (machines.sh).
    o.src_host = None if o.src_host == "local" else o.src_host
    o.dst_host = None if o.dst_host == "local" else o.dst_host
    src = listing(o.src_host, o.src)
    if not src:
        sys.exit(f"wsync: nothing at {o.src_host or 'here'}:{o.src}")
    dst = listing(o.dst_host, o.dst)
    send = sorted(n for n, v in src.items() if n not in dst or not same(v, dst[n]))
    gone = sorted(n for n in dst if n not in src) if not o.no_delete else []
    size = sum(src[n][0] for n in send)
    print(f"wsync: {len(src)} files at the source, {len(send)} to send ({size / 1e6:.1f} MB), {len(gone)} to delete", flush=True)
    if send:
        # In batches, so that no list of names gets too long for either side.
        for i in range(0, len(send), 20000):
            batch = send[i:i + 20000]
            producer = tar_from(o.src_host, o.src, batch)
            consumer = tar_into(o.dst_host, o.dst, producer.stdout)
            producer.stdout.close()
            rc_c = consumer.wait()
            rc_p = producer.wait()
            if rc_c or rc_p:
                sys.exit(f"wsync: the transfer failed (source tar {rc_p}, destination tar {rc_c})")
    delete(o.dst_host, o.dst, gone)
    print(f"wsync: done ({o.src_host or 'here'}:{o.src} -> {o.dst_host or 'here'}:{o.dst})")


if __name__ == "__main__":
    main()
