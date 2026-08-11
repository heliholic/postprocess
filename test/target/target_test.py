#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
#
# Runs the on-target test image on a board and reports its result. Invoked
# through the wrapper the build generates beside the image, which supplies
# everything up to the -- and forwards its own arguments after it:
#   test/target/target_test.py --openocd ... --openocd-config ...
#                              --cpputest-config ... --readelf ...
#                              --image ... --traceclk ... --pin-freq ...
#                              --timeout ... -- [test arguments]
#
# OpenOCD gets two scripts: the board's own openocd.cfg, which brings the probe
# and target up and is the same file an interactive session or a flash uses,
# and the board's cpputest.cfg, which loads and starts this image. Only the
# second is a template, and only the second is written out per run.
#
# The image is never flashed. It is written into RAM over the debug link and
# run from there. Arguments after the -- are stamped into the image's
# .test_data area as a second load, and become its argv. Everything comes back
# on SWO: the report as text (ITM port 0 → stdout, port 1 → stderr), and the
# run's own account of itself as records on port 15 (test/target/events.h).
#
# Those records are the verdict, and the last of them is what ends the run.
# Nothing on the board halts the core, so OpenOCD never exits on its own — it
# sits in its server loop until this script stops it, which is why OpenOCD's
# own exit status means nothing here beyond "it died before the run finished".

"""Drive OpenOCD, decode SWO/ITM, and map the run to a ctest exit status."""

from __future__ import annotations

import argparse
import os
import re
import subprocess
import sys
import tempfile
import threading
import time
from pathlib import Path


# ITM stimulus ports, as the image writes them (test/target/syscalls.c for the
# text, test/target/events.h for the records) and as the board's cpputest.cfg
# enables them in TER.
STDOUT_PORT = 0
STDERR_PORT = 1
EVENT_PORT = 15

# FIN's counts, in the order test/target/events.h writes them.
FIN_FIELDS = ("failures", "tests", "ran", "checks", "ignored", "filtered")

# Marks .test_data as written rather than powered up that way. Four bytes in
# this order, which is what readTestArgs() in test/target/argparse.cpp compares
# against — not a word, so there is no endianness in the wire format.
TEST_ARGS_MAGIC = b"ARGS"


class ItmDecoder:
    """Streaming ITM packet demux. Instrumentation payloads go to on_bytes(port)."""

    def __init__(self, on_bytes):
        self._buf = bytearray()
        self._on_bytes = on_bytes

    def feed(self, data: bytes) -> None:
        self._buf.extend(data)
        self._consume()

    def _consume(self) -> None:
        buf = self._buf
        while buf:
            hdr = buf[0]
            size_code = hdr & 0x3

            if size_code == 0:
                # Sync: a run of zeros ended by 0x80.
                if hdr == 0x00:
                    i = 1
                    while i < len(buf) and buf[i] == 0x00:
                        i += 1
                    if i < len(buf) and buf[i] == 0x80:
                        del buf[: i + 1]
                    elif i < len(buf):
                        del buf[:i]
                    else:
                        return
                    continue
                # Overflow and other non-payload headers: skip the byte.
                del buf[0]
                continue

            size = (1, 2, 4)[size_code - 1]
            need = 1 + size
            if len(buf) < need:
                return

            port = (hdr >> 3) & 0x1F
            payload = bytes(buf[1:need])
            del buf[:need]
            self._on_bytes(port, payload)


class EventStream:
    """The run's own account of itself, decoded from ITM port 15.

    Records are newline-framed and the format is in test/target/events.h.
    A tag this does not know is ignored rather than an error, so an image
    emitting a record newer than this script still runs.
    """

    def __init__(self):
        self._buf = bytearray()
        self.started = False        # RUN seen: the suite reached its first test
        self.current = None         # the test the board is inside, or None
        self.failures = []          # (test, "file:line") for each failure
        self.tally = None           # FIN's counts, as written
        self.status = None          # EXT's verdict
        self.done = threading.Event()

    def feed(self, payload: bytes) -> None:
        self._buf.extend(payload)
        while True:
            end = self._buf.find(b"\n")
            if end < 0:
                return
            record = bytes(self._buf[:end]).decode("ascii", errors="replace")
            del self._buf[: end + 1]
            self._record(record.split(" "))

    def _record(self, fields: list[str]) -> None:
        tag = fields[0]

        if tag == "RUN":
            self.started = True
        elif tag == "TST" and len(fields) >= 3:
            self.current = f"{fields[1]}.{fields[2]}"
        elif tag == "ERR" and len(fields) >= 3:
            # The path is the last field and takes the rest of the line, so it
            # is the one thing here allowed to contain a space.
            self.failures.append((self.current, f"{' '.join(fields[2:])}:{fields[1]}"))
        elif tag == "END":
            self.current = None
        elif tag == "FIN" and len(fields) > len(FIN_FIELDS):
            try:
                self.tally = dict(zip(FIN_FIELDS, [int(f) for f in fields[1:]]))
            except ValueError:
                pass
        elif tag == "EXT" and len(fields) >= 2 and self.started:
            # Only once RUN has been seen: a desynced SWO stream cannot then
            # frame stray bytes into a verdict the board never reported.
            try:
                self.status = int(fields[1])
            except ValueError:
                return
            self.done.set()


def elf_entry_pc(readelf: str, elf: Path) -> str:
    result = subprocess.run(
        [readelf, "-h", str(elf)],
        check=False,
        capture_output=True,
        text=True,
    )
    if result.returncode != 0:
        raise SystemExit(f"target_test: could not read {elf}")

    match = re.search(r"Entry point address:\s*0x([0-9a-fA-F]+)", result.stdout)
    if not match:
        raise SystemExit(f"target_test: {elf} declares no entry point")

    # Bit 0 is the Thumb bit, not part of the PC on Cortex-M.
    entry = int(match.group(1), 16) & 0xFFFFFFFE
    return f"0x{entry:x}"


def elf_symbols(readelf: str, elf: Path, names: set[str]) -> dict[str, int]:
    """Addresses of the named symbols, from the ELF's symbol table."""
    result = subprocess.run(
        [readelf, "-sW", str(elf)],
        check=False,
        capture_output=True,
        text=True,
    )
    if result.returncode != 0:
        raise SystemExit(f"target_test: could not read symbols from {elf}")

    found = {}
    for line in result.stdout.splitlines():
        fields = line.split()
        if len(fields) >= 8 and fields[7] in names:
            found[fields[7]] = int(fields[1], 16)

    missing = names - found.keys()
    if missing:
        raise SystemExit(
            f"target_test: {elf} defines no {', '.join(sorted(missing))} — the "
            "linker script must reserve a .test_data area for the image's argv"
        )

    return found


def write_test_args(path: str, argv: list[str], capacity: int) -> None:
    """Lay out the argv the image reads out of .test_data.

    The marker, then each argument NUL-terminated, then an empty one to end
    the list. NUL-delimited rather than a single line, so an argument can
    carry whitespace of its own. readTestArgs() in test/target/argparse.cpp reads
    this back; the linker script only reserves the space.
    """
    blob = b"".join(arg.encode() + b"\0" for arg in argv) + b"\0"
    payload = TEST_ARGS_MAGIC + blob

    if len(payload) > capacity:
        raise SystemExit(
            f"target_test: {len(payload)} bytes of arguments do not fit the "
            f"image's {capacity}-byte .test_data area"
        )

    Path(path).write_bytes(payload)


def format_cpputest_script(template: Path, **kwargs) -> str:
    """Expand the board's cpputest.cfg template with the caller's substitutions."""
    try:
        text = template.read_text(encoding="utf-8")
    except OSError as exc:
        raise SystemExit(f"target_test: could not read {template}: {exc}") from exc

    try:
        return text.format(**kwargs)
    except (KeyError, ValueError) as exc:
        raise SystemExit(f"target_test: bad format in {template}: {exc}") from exc


def _on_itm_bytes(port: int, payload: bytes, events: EventStream) -> None:
    if port == STDOUT_PORT:
        sys.stdout.buffer.write(payload)
        sys.stdout.buffer.flush()
    elif port == STDERR_PORT:
        sys.stderr.buffer.write(payload)
        sys.stderr.buffer.flush()
    elif port == EVENT_PORT:
        # Behind every byte of report that preceded it in the one stream, so a
        # record is never read before the text it describes has been written.
        events.feed(payload)


def decode_fifo(fifo_path: str, events: EventStream, stop: threading.Event) -> None:
    # O_RDWR so open does not block waiting for OpenOCD's writer.
    fd = os.open(fifo_path, os.O_RDWR | os.O_NONBLOCK)
    try:
        decoder = ItmDecoder(lambda port, payload: _on_itm_bytes(port, payload, events))

        while not stop.is_set():
            try:
                chunk = os.read(fd, 4096)
            except BlockingIOError:
                time.sleep(0.01)
                continue
            if chunk:
                decoder.feed(chunk)
            else:
                time.sleep(0.01)

        while True:
            try:
                chunk = os.read(fd, 4096)
            except BlockingIOError:
                break
            if not chunk:
                break
            decoder.feed(chunk)
    finally:
        os.close(fd)


def run(args: argparse.Namespace) -> int:
    elf = Path(args.image)
    if not elf.is_file():
        raise SystemExit(f"target_test: no test image at {elf}")

    board_script = Path(args.openocd_config)
    if not board_script.is_file():
        raise SystemExit(f"target_test: no board script at {board_script}")

    cpputest_template = Path(args.cpputest_config)
    if not cpputest_template.is_file():
        raise SystemExit(f"target_test: no cpputest script at {cpputest_template}")

    entry_pc = elf_entry_pc(args.readelf, elf)
    symbols = elf_symbols(args.readelf, elf, {"__test_data_start", "__test_data_end"})
    args_addr = symbols["__test_data_start"]
    args_capacity = symbols["__test_data_end"] - args_addr

    fifo_dir = tempfile.mkdtemp(prefix="rfx-swo-")
    fifo_path = os.path.join(fifo_dir, "swo.fifo")
    log_path = os.path.join(fifo_dir, "openocd.log")
    cpputest_path = os.path.join(fifo_dir, "cpputest.cfg")
    args_path = os.path.join(fifo_dir, "args.bin")
    os.mkfifo(fifo_path)

    # argv[0] first, as any caller's own argv has it.
    write_test_args(args_path, [elf.stem, *args.test_args], args_capacity)

    # TCL braces protect paths with spaces.
    Path(cpputest_path).write_text(
        format_cpputest_script(
            cpputest_template,
            elf="{" + str(elf) + "}",
            fifo="{" + fifo_path + "}",
            args_image="{" + args_path + "}",
            args_addr=f"0x{args_addr:x}",
            entry_pc=entry_pc,
            traceclk=args.traceclk,
            pin_freq=args.pin_freq,
        ),
        encoding="utf-8",
    )

    events = EventStream()
    stop = threading.Event()
    decoder_thread = threading.Thread(
        target=decode_fifo,
        args=(fifo_path, events, stop),
        name="itm-decoder",
        daemon=True,
    )
    decoder_thread.start()

    # Board first: the load script picks up the target and transport it names.
    openocd_cmd = [
        args.openocd,
        "-f",
        str(board_script),
        "-f",
        cpputest_path,
    ]

    timed_out = False
    proc = None
    try:
        with open(log_path, "w", encoding="utf-8") as log_f:
            proc = subprocess.Popen(
                openocd_cmd,
                stdout=log_f,
                stderr=subprocess.STDOUT,
            )
            deadline = time.monotonic() + args.timeout
            try:
                # Whichever comes first: the run reports its verdict, OpenOCD
                # dies, or the board has had long enough. Only the first is a
                # run that happened.
                while not events.done.wait(0.05):
                    if proc.poll() is not None:
                        break
                    if time.monotonic() >= deadline:
                        timed_out = True
                        break
            finally:
                _stop_openocd(proc)
    finally:
        stop.set()
        decoder_thread.join(timeout=5)

    try:
        if events.status is not None:
            if events.status == 0:
                return 0
            _report_failures(events)
            return 1

        if timed_out:
            where = f" while running {events.current}" if events.current else ""
            print(
                f"The on-target run reported no verdict within {args.timeout:g}s"
                f"{where}.\n"
                "The image faulted or hung: it is loaded and started, but never "
                "reached the end of its run.",
                file=sys.stderr,
            )
            # Only when the suite never started, which is the case where the
            # suspect is outside the image. A suite that started and then hung
            # has already said everything the log could add.
            if not events.started:
                _dump_openocd_log(log_path)
            return 1

        print(
            f"The on-target run did not complete (OpenOCD exited "
            f"{proc.returncode}).\n"
            "The board must be attached and powered, with no other process holding "
            "the debug probe.",
            file=sys.stderr,
        )
        _dump_openocd_log(log_path)
        return 1
    finally:
        for path in (fifo_path, log_path, cpputest_path, args_path):
            try:
                os.remove(path)
            except OSError:
                pass
        try:
            os.rmdir(fifo_dir)
        except OSError:
            pass


def _stop_openocd(proc) -> None:
    """End OpenOCD, which nothing on the board does for us.

    The run leaves the core spinning rather than halted, so OpenOCD stays in
    its server loop holding the probe until it is stopped from here — on every
    path out, including a Ctrl-C or a run that never reported.
    """
    if proc is None or proc.poll() is not None:
        return

    proc.terminate()
    try:
        proc.wait(timeout=5)
    except subprocess.TimeoutExpired:
        proc.kill()
        proc.wait(timeout=5)


def _report_failures(events: EventStream) -> None:
    """Name what failed, on stderr, beside the report already on stdout."""
    for test, where in events.failures:
        print(f"{test or 'outside any test'}: {where}", file=sys.stderr)

    if events.failures:
        print(f"{len(events.failures)} on-target test failure(s)", file=sys.stderr)
    elif events.tally and events.tally["ran"] == 0:
        # The suite started and ran nothing, which is a filter that matched
        # nothing. Worth saying outright: it is the one failing verdict with no
        # failing test behind it.
        print(
            f"No test ran: nothing matched the filter, out of "
            f"{events.tally['tests']} in the image.",
            file=sys.stderr,
        )
    else:
        # A failing verdict with neither a failure nor a tally behind it is the
        # runner refusing the run before it started — a flag it does not know,
        # most often. Its own output already said which.
        print(
            "The on-target run failed without running anything; the runner "
            "rejected the run itself — see the report above.",
            file=sys.stderr,
        )


def _dump_openocd_log(log_path: str) -> None:
    try:
        text = Path(log_path).read_text(encoding="utf-8", errors="replace")
    except OSError:
        return
    if text.strip():
        print("--- openocd log ---", file=sys.stderr)
        print(text, file=sys.stderr, end="" if text.endswith("\n") else "\n")


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--openocd", required=True)
    parser.add_argument("--openocd-config", required=True)
    parser.add_argument("--cpputest-config", required=True)
    parser.add_argument("--readelf", required=True)
    parser.add_argument("--image", required=True)
    parser.add_argument("--traceclk", required=True, type=int)
    parser.add_argument("--pin-freq", required=True, type=int)

    # Seconds to wait for the run's closing record. Nothing else ends a run
    # that faults or hangs: the board is never going to answer, and OpenOCD
    # would hold the probe until something took it away.
    parser.add_argument("--timeout", type=float, default=45.0)

    # Positional, so a leading dash after the -- reads as a test argument
    # rather than an option this script does not have.
    parser.add_argument(
        "test_args",
        nargs="*",
        metavar="-- [test arguments]",
        help="passed to the image as its argv (CppUTest's own flags)",
    )

    return run(parser.parse_args())


if __name__ == "__main__":
    sys.exit(main())
