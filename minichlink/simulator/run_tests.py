#!/usr/bin/env python3
"""Run minichlink with the simulated LinkE and chip against a real gdb, and check the results.

Usage: run_tests.py [part of a test name]
"""
import os
import re
import signal
import socket
import struct
import subprocess
import sys
import tempfile
import time

HERE = os.path.dirname(os.path.abspath(__file__))
GDB = os.environ.get("GDB", "gdb-multiarch")
CONNECT = "target extended-remote :3333"
RESET = ["monitor reset halt", "maintenance flush register-cache"]


class Server:
    def __init__(self, *options, env=None):
        self.log = tempfile.TemporaryFile()
        environment = dict(os.environ, SIM_PROGRAM=os.path.join(HERE, "blink.bin"), SIM_LOG="1", **(env or {}))
        self.process = subprocess.Popen([os.path.join(HERE, "minichlink-sim"), *options], stdin=subprocess.DEVNULL,
                                        stdout=self.log, stderr=self.log, env=environment)
        deadline = time.time() + 10
        while "GDBServer Running" not in self.output() and self.process.poll() is None and time.time() < deadline:
            time.sleep(0.05)
        time.sleep(0.2)

    def output(self):
        # pread does not move the position, which the server shares.
        return os.pread(self.log.fileno(), 1 << 22, 0).decode(errors="replace")

    def states(self):
        return re.findall(r"SIM: state halted=(\d) pc=(\w+) mcause=(\w+) flash=(\w+)", self.output())

    def resets(self):
        return self.output().count("SIM: ndmreset")

    def state(self):
        count = len(self.states())
        self.process.send_signal(signal.SIGUSR1)
        deadline = time.time() + 5
        while len(self.states()) == count and time.time() < deadline:
            time.sleep(0.05)
        halted, pc, mcause, flash = self.states()[-1]
        return {"running": halted == "0", "crashed": mcause != "0", "flash": flash}

    def alive(self):
        return self.process.poll() is None

    def wait(self, timeout=5):
        try:
            return self.process.wait(timeout)
        except subprocess.TimeoutExpired:
            return None

    def close(self):
        if self.alive():
            self.process.kill()
        self.process.wait()
        self.log.close()


def gdb(*commands):
    args = [GDB, "-q", "-batch", "-ex", "set osabi none", "-ex", "set remotetimeout 5"]
    for command in commands:
        args += ["-ex", command]
    args.append(os.path.join(HERE, "blink.elf"))
    return subprocess.run(args, stdin=subprocess.DEVNULL, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=60,
                          text=True).stdout


def check(condition, text, details=""):
    if not condition:
        raise AssertionError(text + ("\n" + details if details else ""))


def check_running(server):
    time.sleep(0.3)
    state = server.state()
    check(state == {"running": True, "crashed": False, "flash": "original"}, "program does not run: %s" % state)


def in_program(text):
    return re.search(r"#\d+ .*main \(\) at .*blink\.c", text) is not None


TESTS = []


def test(*options, env=None):
    def register(function):
        TESTS.append((function.__name__, options, env, function))
        return function
    return register


@test("-a", "-G")
def detach(server):
    gdb(CONNECT, *RESET, "tbreak main", "continue", "detach")
    check(server.alive(), "server ended")
    check_running(server)


@test("-a", "-G")
def disconnect(server):
    gdb(CONNECT, *RESET, "break main", "continue", "disconnect")
    check(server.alive(), "server ended")
    check_running(server)


@test("-a", "-G")
def kill_and_attach(server):
    resets = server.resets()
    out = gdb(CONNECT, "tbreak main", "continue", "kill", "shell sleep 0.5", "attach 1", "backtrace", "detach")
    check(server.resets() == resets + 1, "kill must reset the chip once")
    check(in_program(out), "no backtrace", out)
    check_running(server)


@test("-a", "-G")
def load(server):
    out = gdb(CONNECT, *RESET, "load", "break main", "continue", "compare-sections", "detach")
    check(out.count("matched.") == 2 and "MIS" not in out, "program not loaded", out)
    check_running(server)


@test("-e", "-G")
def dock_without_reset(server):
    check_running(server)
    for _ in range(2):
        out = gdb(CONNECT, "backtrace", "detach")
        check(in_program(out), "no backtrace", out)
    check(server.resets() == 0, "the chip was reset")
    check_running(server)


@test("-e", "-G", env={"SIM_CONNECT_HALTS": "1"})
def dock_linke_halts(server):
    check_running(server)
    check(in_program(gdb(CONNECT, "backtrace", "detach")), "no backtrace")
    check(server.resets() == 0, "the chip was reset")


@test("-A", "-G")
def halt_without_reset(server):
    check(not server.state()["running"], "the chip is not halted")
    check(in_program(gdb(CONNECT, "backtrace", "detach")), "no backtrace")
    check(server.resets() == 0, "the chip was reset")
    check_running(server)


@test("-C", "linke", "-A", "-G")
def programmer_option_first(server):
    check(server.resets() == 0, "the chip was reset")


@test("-e", "-G", env={"SIM_NO_CHIP": "1"})
def no_chip(server):
    check(server.wait() not in (0, None), "minichlink must end with an error")


@test("-e", "-G")
def monitor_resume(server):
    out = gdb(CONNECT, "x/2x 0x20000000", "monitor halt", "monitor resume", "disconnect", CONNECT, "backtrace", "detach")
    check(in_program(out), "no backtrace", out)
    check_running(server)


@test("-e", "-G")
def monitor_after_detach(server):
    gdb(CONNECT, "detach", "monitor halt", "disconnect")
    check(not server.state()["running"], "the chip is not halted")
    out = gdb(CONNECT, "detach", "monitor halt", "monitor resume", "monitor halt", "attach 1", "backtrace", "detach")
    check(in_program(out), "no backtrace", out)
    check_running(server)


@test("-a", "-G")
def breakpoint_after_reset_run(server):
    out = gdb(CONNECT, "monitor reset run", *RESET, "tbreak main", "continue", "backtrace 1", "detach")
    check(re.search(r"#0  main \(\)", out), "breakpoint not hit", out)
    check_running(server)


@test("-a", "--gdb-once")
def gdb_once(server):
    gdb(CONNECT, "break main", "continue")
    check(server.wait() == 0, "server must end with 0")


@test("-a", "-g")
def gdb_once_kill(server):
    gdb(CONNECT, "break main", "continue", "kill")
    check(server.wait() == 0, "server must end with 0")


@test("-a", "--gdb-keep")
def monitor_shutdown(server):
    gdb(CONNECT, "break main", "continue", "monitor shutdown", "shell sleep 1")
    check(server.wait() == 0, "server must end with 0")


@test("-a", "--unknown")
def unknown_option(server):
    check("Unknown command --unknown" in server.output(), "no error message")


def run_program_with_breakpoint():
    """gdb in the background. The program runs, the breakpoint in the flash is never hit."""
    args = [GDB, "-q"]
    for command in ["set osabi none", "set confirm off", CONNECT, *RESET, "break DefaultIRQHandler", "continue"]:
        args += ["-ex", command]
    process = subprocess.Popen(args + [os.path.join(HERE, "blink.elf")], stdin=subprocess.PIPE,
                               stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, start_new_session=True)
    time.sleep(3)
    return process


@test("-a", "-G")
def gdb_crashes(server):
    client = run_program_with_breakpoint()
    check(server.state()["flash"] == "changed", "no breakpoint in the flash")
    client.kill()
    client.wait()
    time.sleep(0.5)
    check(server.alive(), "server ended")
    check_running(server)


def signal_test(number):
    def function(server):
        client = run_program_with_breakpoint()
        server.process.send_signal(number)
        result = server.wait()
        client.kill()
        client.wait()
        check(result == 0, "server must end with 0, not %s" % result)
    function.__name__ = "signal_" + signal.Signals(number).name
    test("-a", "-G")(function)


for number in (signal.SIGINT, signal.SIGTERM, signal.SIGHUP):
    signal_test(number)


@test("-a", "-G")
def connection_reset(server):
    with socket.create_connection(("localhost", 3333)) as connection:
        for data in (b"Z1,8000242,2", b"c"):
            connection.sendall(b"$" + data + b"#%02x" % (sum(data) & 0xff))
            time.sleep(0.5)
        connection.setsockopt(socket.SOL_SOCKET, socket.SO_LINGER, struct.pack("ii", 1, 0))
    time.sleep(0.5)
    check(server.alive(), "server ended")
    check_running(server)


def main():
    wanted = sys.argv[1] if len(sys.argv) > 1 else ""
    failed = 0
    for name, options, env, function in TESTS:
        if wanted not in name:
            continue
        server = Server(*options, env=env)
        try:
            function(server)
            print("ok      " + name, flush=True)
        except Exception as error:  # A failed test must not stop the others.
            failed += 1
            print("FAILED  %s: %s" % (name, error), flush=True)
        finally:
            server.close()
    print("%d failed" % failed)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
