"""Run the isolated NFC shell from application RAM, then reset to installed firmware."""
import argparse
import os
from pathlib import Path
import shutil
import struct
import subprocess
import tempfile
import time

from elftools.elf.elffile import ELFFile
import serial


def prepare_image(path, directory):
    base, limit = 0x20000000, 0x20080000
    commands = []
    with path.open("rb") as stream:
        elf = ELFFile(stream)
        if elf["e_machine"] != "EM_ARM":
            raise ValueError("Expected an nRF5340 application-core ELF")
        symbols = elf.get_section_by_name(".symtab")
        vector = symbols.get_symbol_by_name("_vector_start") if symbols else None
        if not vector:
            raise ValueError("Missing Cortex-M vector table")
        vector = vector[0]["st_value"]
        sp = pc = 0
        for i, seg in enumerate(elf.iter_segments()):
            if seg["p_type"] != "PT_LOAD" or not seg["p_filesz"]:
                continue
            addr, payload = seg["p_paddr"], seg.data()
            if not base <= addr < addr + len(payload) <= limit:
                raise ValueError("Refusing a load segment outside application RAM")
            binary = directory / f"segment{i}.bin"
            binary.write_bytes(payload)
            commands += [f'loadbin "{binary}", 0x{addr:x}', f'verifybin "{binary}", 0x{addr:x}']
            if addr <= vector <= addr + len(payload) - 8:
                sp, pc = struct.unpack_from("<II", payload, vector - addr)
        if not commands or not base < sp <= limit or not base <= pc < limit or not pc & 1:
            raise ValueError("Expected RAM stack and reset vector")
        # Start in the reset context, with IRQ masking as on Cortex-M reset.
        return ["r", "h", *commands, f"w4 0xE000ED08, 0x{vector:x}",
                f"wreg MSP, 0x{sp:x}", f"setpc 0x{pc & ~1:x}", "g", "exit"]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("elf", type=Path)
    parser.add_argument("--port", required=True)
    parser.add_argument("--probe", required=True, help="J-Link serial number")
    parser.add_argument("--jlink", default=shutil.which("JLink.exe") or shutil.which("JLinkExe"))
    parser.add_argument("--command", action="append", help="Run NFC shell command(s), then reset")
    args = parser.parse_args()
    if not args.jlink:
        tools = sorted(Path(os.environ.get("ProgramFiles", ""),"SEGGER").glob("JLink*/JLink.exe"))
        if not tools:
            parser.error("Specify --jlink with the path to SEGGER J-Link Commander")
        args.jlink = str(tools[-1])
    if not args.probe.isdecimal():
        parser.error("The probe serial number must be numeric")

    with tempfile.TemporaryDirectory() as tmp, serial.Serial(args.port,115200,timeout=.2) as uart:
        directory = Path(tmp)
        def jlink(commands):
            script = directory / "commands.jlink"
            script.write_text("\n".join(commands)+"\n", encoding="utf-8")
            result = subprocess.run([args.jlink,"-NoGui","1","-AutoConnect","1","-ExitOnError","1",
                "-USB",args.probe,"-Device","NRF5340_XXAA_APP","-If","SWD","-Speed","4000",
                "-CommanderScript",str(script)],capture_output=True,text=True,timeout=45)
            if result.returncode or "J-Link>exit" not in result.stdout:
                raise RuntimeError("J-Link operation failed: "+result.stdout[-900:])

        def response():
            end = time.monotonic()+15
            output = bytearray()
            while time.monotonic()<end and b"nfc-test:~$" not in output:
                output.extend(uart.read(uart.in_waiting or 1))
            if b"nfc-test:~$" not in output:
                raise RuntimeError("The RAM test shell did not return its prompt")
            return output.decode("utf-8","replace")

        commands = prepare_image(args.elf,directory)
        uart.reset_input_buffer()
        try:
            jlink(commands)
            response()
            print("RAM NFC shell ready. Enter NFC commands, or quit to restore the DK.")
            pending = iter(args.command) if args.command else None
            while True:
                command = next(pending,None) if pending else input("> ").strip()
                if command is None or command == "quit":
                    break
                if not command.startswith("nfc ") or any(ord(c)<32 for c in command):
                    raise ValueError("Expected a single nfc shell command")
                uart.write(command.encode()+b"\r")
                print(response(),flush=True)
        finally:
            jlink(["r","g","exit"])
            print("DK reset to its installed firmware.")


if __name__ == "__main__":
    main()
