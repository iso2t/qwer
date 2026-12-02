"""Compare a built Cloth qwer with the C reference on the current host."""

import argparse
import errno
import itertools
import os
from pathlib import Path
import socket
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]
WINDOWS = os.name == "nt"


def run(executable, args, cwd, env, terminal=False):
    # Give both implementations the same argv[0] for usage diagnostics.
    command = ["qwer", *map(str, args)]
    if not terminal:
        result = subprocess.run(command, executable=executable, cwd=cwd, env=env,
                                capture_output=True, timeout=30)
        return result.returncode, result.stdout, result.stderr

    import pty
    import select

    master, slave = pty.openpty()
    try:
        with subprocess.Popen(command, executable=executable, cwd=cwd, env=env,
                              stdout=slave, stderr=subprocess.PIPE) as process:
            os.close(slave)
            slave = None
            output = bytearray()
            while True:
                if not select.select([master], [], [], 30)[0]:
                    process.kill()
                    raise TimeoutError(f"no terminal output from {command!r}")
                try:
                    chunk = os.read(master, 65536)
                except OSError as error:
                    if error.errno == errno.EIO:
                        break
                    raise
                if not chunk:
                    break
                output.extend(chunk)
            errors = process.communicate(timeout=30)[1]
            return process.returncode, bytes(output), errors
    finally:
        if slave is not None:
            os.close(slave)
        os.close(master)


def check_equal(label, actual, expected):
    if actual != expected:
        raise AssertionError(f"{label}\nCloth: {actual!r}\n    C: {expected!r}")


def fixture(root):
    root.mkdir()
    for name in ["zdir", "Beta", "apple", ".hidden-dir", "-dir"]:
        (root / name).mkdir()
    for name, size in [("z.txt", 10239), ("middle", 10240), ("A.txt", 1536),
                       (".secret", 1), ("zero", 0), ("tie", 1280),
                       ("run.exe", 8), ("megabyte", 1024**2)]:
        with (root / name).open("wb") as stream:
            stream.truncate(size)
    if not WINDOWS:
        (root / "APPLE").mkdir()
        (root / "dir-alias").symlink_to("apple")
        (root / "dangling").symlink_to("absent")
        (root / "middle").chmod(0o751)
        os.link(root / "A.txt", root / "hard-link")
        os.mkfifo(root / "fifo")
        with socket.socket(socket.AF_UNIX) as sock:
            sock.bind(str(root / "socket"))
        with open(os.fsencode(root) + b"/raw-\xff", "wb") as stream:
            stream.write(b"x")
        if os.sysconf("SC_LONG_BIT") == 64:
            with (root / "large").open("wb") as stream:
                stream.truncate(5 * 1024**3)


def check_windows_unicode(port, reference, temp, env):
    parent = temp / "ascii-path"
    parent.mkdir()
    leaf = "name.txt"
    (parent / leaf).write_bytes(b"x" * 1536)
    code, baseline, errors = run(reference, ["-lhn", parent], temp, env)
    assert code == 0 and not errors
    # The same file keeps its permissions, owner, group, size and mtime across renames.
    accented = temp / "café"
    if str(accented).encode("mbcs", errors="replace").decode("mbcs") == str(accented):
        parent.rename(accented)
        parent = accented
        code, output, errors = run(reference, ["-lhn", parent], temp, env)
        check_equal("ANSI-representable directory argument", run(port, ["-lhn", parent], temp, env),
                    (code, output.decode("mbcs").encode("utf-8"), errors))
    wide = temp / "café-😀"
    parent.rename(wide)
    name = "文件-é-😀.txt"
    (wide / leaf).rename(wide / name)
    expected = baseline.decode("mbcs").replace(leaf, name).encode("utf-8")
    check_equal("wide path, filename, metadata and UTF-8 redirect",
                run(port, ["-lhn", wide], temp, env), (0, expected, b""))
    check_equal("plain Unicode name", run(port, ["-n", wide], temp, env),
                (0, name.encode("utf-8") + b"\r\n", b""))


def check(port, reference, temp):
    root = temp / "listing"
    fixture(root)
    env = dict(os.environ, LC_ALL="C", TZ="EST5")
    env.pop("POSIXLY_CORRECT", None)

    def compare(args, cwd=root, terminal=False, environment=env):
        expected = run(reference, args, cwd, environment, terminal)
        if WINDOWS:
            code, output, errors = expected
            expected = code, output.decode("mbcs").encode("utf-8"), errors.decode("mbcs").encode("utf-8")
        actual = run(port, args, cwd, environment, terminal)
        check_equal((args, terminal), actual, expected)
        return actual

    for count in range(5):
        for flags in itertools.combinations("alhn", count):
            args = ["-" + "".join(flags), root] if flags else [root]
            status, output, errors = compare(args)
            assert status == 0 and not errors and b"\x1b[" not in output
            if "l" in flags and "h" in flags:
                assert b"10.0K" in output and b"10K" in output and b"1.5K" in output

    for args in [[], ["-al", "-hn", "."], ["--", "-dir"], ["-n", "Beta", "middle"],
                 ["-ln", "Beta"], ["-n", "absent"], ["-n", "A.txt"], ["-n", ""],
                 ["-x"], ["-az"], ["--help"], [".", "-a"], [".", "-x"]]:
        compare(args)
    compare([".", "-x"], environment=dict(env, POSIXLY_CORRECT="1"))

    many = temp / "many"
    many.mkdir()
    for i in range(75, 0, -1):
        (many / f"Dir-{i}").mkdir()
        (many / f"file-{i}").touch()
    compare(["-n", many])

    if WINDOWS:
        check_windows_unicode(port, reference, temp, env)
    else:
        compare(["-é"])
        for args in [[], ["-alh"], ["-n"]]:
            code, output, errors = compare(args, terminal=True)
            assert code == 0 and not errors
            assert (b"\x1b[" in output) == (args != ["-n"])
            assert b"raw-\xff" in output
        if os.geteuid() != 0:
            restricted = temp / "read-only"
            restricted.mkdir()
            (restricted / "visible").touch()
            restricted.chmod(0o444)
            try:
                compare(["-n", restricted])
                compare(["-ln", restricted])
            finally:
                restricted.chmod(0o755)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("executable", type=Path, help="the Cloth executable built by Shuttle")
    parser.add_argument("--cc", default=os.environ.get("CC", "gcc" if WINDOWS else "cc"))
    args = parser.parse_args()
    port = args.executable.resolve(strict=True)
    with tempfile.TemporaryDirectory(prefix="qwer-test-") as directory:
        temp = Path(directory)
        reference = temp / ("reference.exe" if WINDOWS else "reference")
        command = [args.cc, "-std=gnu11", str(ROOT / "qwer.c"), "-o", str(reference)]
        if WINDOWS:
            command.append("-ladvapi32")
        subprocess.run(command, check=True)
        check(port, reference, temp)
    print("Passed output, diagnostics and exit-status comparisons for all 16 flag combinations and fixtures.")


if __name__ == "__main__":
    main()
