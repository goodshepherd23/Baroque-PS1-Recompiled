#!/usr/bin/env python3
"""A refused disc must tell the player which disc this title needs.

Runs the setup script on a stand-in image, then passes its real output through
the setup program's own error handling (compiled from psxrecomp's host source).
Run it on a psxrecomp tree with patches/*.patch applied. The second half needs
a C compiler (CC, cc, gcc or clang) and is reported as skipped without one.
"""

import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile


ROOT = Path(__file__).resolve().parents[1]
CLI = ROOT / "psxrecomp" / "psxrecomp_cli.py"
HOST = ROOT / "psxrecomp" / "host" / "psxrecomp_codegen_host.c"
NEEDED = ("Wrong disc", "Japanese", "SLPM-86328", "English v1.02", ".chd")
# handle_progress_line's message buffer is 240 bytes and the wizard's error
# buffer 256, so a longer text would be cut off.
MAX_LEN = 239

MAIN_C = r"""
int main(int argc, char** argv) {
    CliTail t;
    char line[2048], err[256];
    memset(&t, 0, sizeof(t));
    while (fgets(line, sizeof(line), stdin)) {
        line[strcspn(line, "\r\n")] = '\0';
        cli_tail_note(&t, line);
    }
    cli_fail_msg(err, sizeof(err), "psxrecomp generate", atol(argv[1]), &t);
    puts(err);
    return argc != 2;
}
"""


def check(ok: bool, what: str) -> None:
    if not ok:
        raise AssertionError(what)


def run_cli(command: str, disc: Path, project: Path) -> str:
    proc = subprocess.run(
        [sys.executable, str(CLI), command, "--project-root", str(project),
         "--config", str(ROOT / "game.toml"), "--disc", str(disc),
         "--json-progress"],
        stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True,
        encoding="utf-8", timeout=60,
    )
    check(proc.returncode == 3,
          f"{command}: exit {proc.returncode}, expected 3\n{proc.stdout}")
    return proc.stdout


def check_message(text: str, where: str) -> None:
    for word in NEEDED:
        check(word in text, f"{where}: {word!r} missing from {text!r}")
    check(len(text) <= MAX_LEN, f"{where}: {len(text)} characters, limit {MAX_LEN}")
    check(text.isascii() and '"' not in text, f"{where}: plain ASCII only")


def host_source() -> str:
    src = HOST.read_text(encoding="utf-8")

    def cut(start: str, end: str) -> str:
        a = src.index(start)
        return src[a:src.index(end, a)]

    return (
        "#include <stdio.h>\n#include <stdlib.h>\n#include <string.h>\n"
        + cut("static int json_get_string(", "static int json_get_number(")
        + cut("/* Last-lines capture", "#if defined(_WIN32)")
        + MAIN_C
    )


def main() -> int:
    with tempfile.TemporaryDirectory() as tmp_name:
        tmp = Path(tmp_name)
        (tmp / "track1.bin").write_bytes(bytes(2352 * 20))
        disc = tmp / "other.cue"
        disc.write_text(
            'FILE "track1.bin" BINARY\n  TRACK 01 MODE2/2352\n    INDEX 01 00:00:00\n',
            encoding="utf-8",
        )

        output = ""
        for command in ("verify-disc", "generate"):
            output = run_cli(command, disc, tmp)
            events = [json.loads(s) for s in output.splitlines() if s.startswith("{")]
            errors = [e["message"] for e in events if e.get("event") == "error"]
            check(len(errors) == 1, f"{command}: {len(errors)} error events")
            check_message(errors[0], command)
            # Kept for bug reports, outside the message the player reads.
            logs = " ".join(e.get("message", "") for e in events if e.get("event") == "log")
            check("md5=" in logs, f"{command}: digests missing from the log")

        cc = os.environ.get("CC") or next(
            (c for c in ("cc", "gcc", "clang") if shutil.which(c)), None)
        if not cc:
            print("PASS: setup script (setup program SKIPPED: no C compiler)")
            return 0
        source, exe = tmp / "host.c", tmp / "host_test.exe"
        source.write_text(host_source(), encoding="utf-8")
        subprocess.run([cc, "-o", str(exe), str(source)], check=True)

        def shown(code: str, text: str) -> str:
            return subprocess.run([str(exe), code], input=text, text=True,
                                  stdout=subprocess.PIPE, check=True).stdout.strip()

        check_message(shown("3", output), "setup program")
        check("wrong dump" in shown("3", ""), "no script message: old text expected")
        other = shown("1", '{"event":"error","message":"cmake failed"}\n')
        check(other == "psxrecomp generate failed (exit 1): cmake failed",
              f"other errors changed: {other!r}")

    print("PASS: a refused disc names the disc this title needs")
    return 0


if __name__ == "__main__":
    try:
        sys.exit(main())
    except (OSError, ValueError, AssertionError, subprocess.SubprocessError) as exc:
        print(f"FAIL: {exc}", file=sys.stderr)
        sys.exit(1)
