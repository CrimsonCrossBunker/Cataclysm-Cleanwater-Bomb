#!/usr/bin/env python3
"""Exercise headless simulation and dedicated server CLIs without a display.

Run with --binary <ccb_headless> --basepath <source directory>.  Optional
--server-binary, --network-harness, and --tiles-binary enable dedicated-server
E2E transport tests and GUI-binary --server guard checks.
"""

import argparse
import hashlib
import json
import os
from pathlib import Path
import selectors
import signal
import socket
import subprocess
import tempfile
import time
import unittest


def stripped_env():
    env = os.environ.copy()
    for key in (
        "DISPLAY", "WAYLAND_DISPLAY", "WAYLAND_SOCKET",
        "DBUS_SESSION_BUS_ADDRESS", "SDL_VIDEO_DRIVER",
        "SDL_RENDER_DRIVER", "SDL_AUDIODRIVER",
    ):
        env.pop(key, None)
    return env


def free_udp_port():
    with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as sock:
        sock.bind(("127.0.0.1", 0))
        return sock.getsockname()[1]


def compute_content_hash(mods):
    digest = hashlib.sha256(b"ccb-mods-v1\x00")
    for mod in mods:
        raw = mod.encode("utf-8")
        digest.update(len(raw).to_bytes(4, "big") + raw)
    return digest.hexdigest()


def load_saved_player_state(save_dir, name):
    sav_files = sorted(save_dir.glob("*.sav"))
    if not sav_files:
        raise AssertionError(f"No .sav files created in {save_dir}")
    text = sav_files[0].read_text(encoding="utf-8")
    json_body = text[text.find("{"):]
    payload = json.loads(json_body)
    player_obj = dict(payload["player"])
    player_obj["name"] = name
    player_obj.setdefault("weapon_bionic_uid", 0)
    return {"schema": 1, "character": player_obj}


class HarnessPeer:
    def __init__(self, binary, *args):
        self.stderr_log = tempfile.TemporaryFile(mode="w+", encoding="utf-8")
        self.process = subprocess.Popen(
            [str(binary), *map(str, args)],
            stdin=subprocess.PIPE, stdout=subprocess.PIPE,
            stderr=self.stderr_log, text=True, encoding="utf-8", bufsize=1,
        )
        self.selector = selectors.DefaultSelector()
        self.selector.register(self.process.stdout, selectors.EVENT_READ)

    def read_line(self, timeout=15):
        deadline = time.monotonic() + timeout
        while True:
            remaining = deadline - time.monotonic()
            if remaining <= 0 or not self.selector.select(remaining):
                raise AssertionError("network_harness response timeout")
            raw_line = self.process.stdout.readline()
            if raw_line == "":
                self.stderr_log.seek(0)
                err = self.stderr_log.read()
                raise AssertionError(
                    f"network_harness exited ({self.process.poll()}): {err}"
                )
            line = raw_line.rstrip("\r\n")
            if line:
                return line

    def command(self, cmd, timeout=15):
        self.process.stdin.write(cmd + "\n")
        self.process.stdin.flush()
        return self.read_line(timeout=timeout)

    def next_message(self, timeout=15):
        line = self.command("next", timeout=timeout)
        if line == "EMPTY":
            return None
        if not line.startswith("MESSAGE "):
            raise AssertionError(f"Unexpected harness output: {line}")
        return json.loads(line[len("MESSAGE "):])

    def read_until(
        self, predicate, attempts=4, fail_on_reject=True, label="packet"
    ):
        last_msgs = []
        for _ in range(attempts):
            msg = self.next_message()
            if msg is None:
                continue
            if predicate(msg):
                return msg
            if fail_on_reject and msg.get("type") in ("reject", "error"):
                raise AssertionError(
                    f"[{label}] Server rejected/errored: {msg}"
                )
            last_msgs.append(msg.get("type"))
        raise AssertionError(
            f"[{label}] Expected protocol packet was not received "
            f"(saw={last_msgs})"
        )

    def close(self):
        if self.process.poll() is None:
            try:
                self.process.stdin.write("stop\n")
                self.process.stdin.flush()
            except BrokenPipeError:
                pass
            try:
                self.process.wait(timeout=8)
            except subprocess.TimeoutExpired:
                self.process.kill()
                self.process.wait()
        self.selector.close()
        self.process.stdout.close()
        self.stderr_log.close()
        if self.process.stdin:
            self.process.stdin.close()


class HeadlessCommandLineTest(unittest.TestCase):
    binary: Path
    basepath: Path
    tiles_binary: Path = None

    def setUp(self):
        temporary = tempfile.TemporaryDirectory(prefix="ccb-headless-cli-")
        self.addCleanup(temporary.cleanup)
        self.root = Path(temporary.name)
        self.user = self.root / "user"
        self.user.mkdir()
        self.report = self.root / "completion.json"
        self.environment = stripped_env()

    def _is_ccb_headless(self):
        return self.binary.name == "ccb_headless"

    def _replay_binary(self):
        if self._is_ccb_headless():
            if self.tiles_binary is None:
                self.skipTest(
                    "ccb_headless does not host --replay-play; "
                    "pass --tiles-binary"
                )
            return self.tiles_binary
        return self.binary

    def invoke(self, *arguments, timeout=45):
        target = self._replay_binary()
        env = dict(self.environment)
        if self.tiles_binary is not None and target == self.tiles_binary:
            env["SDL_VIDEODRIVER"] = "offscreen"
            env["SDL_AUDIODRIVER"] = "dummy"
        return subprocess.run(
            [str(target), "--basepath", str(self.basepath) + "/",
             "--userdir", str(self.user) + "/", *map(str, arguments)],
            cwd=self.basepath, env=env, stdin=subprocess.DEVNULL,
            capture_output=True, text=True, timeout=timeout,
        )

    def invoke_verify(self, *arguments, timeout=60):
        if self._is_ccb_headless():
            return subprocess.run(
                [str(self.binary), "--datadir", str(self.basepath / "data"),
                 "--userdir", str(self.user) + "/", *map(str, arguments)],
                cwd=self.basepath,
                env=self.environment,
                stdin=subprocess.DEVNULL,
                capture_output=True, text=True, timeout=timeout,
            )
        return self.invoke(*arguments, timeout=timeout)

    def assert_rejected(self, result):
        self.assertGreater(result.returncode, 0, result.stdout + result.stderr)

    def test_version_does_not_require_input(self):
        result = self.invoke("--version")
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertIn("Cataclysm", result.stdout)

    def test_help_does_not_require_input(self):
        result = self.invoke("--help")
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertIn("--replay-play", result.stdout)

    def test_missing_input_is_rejected_before_entering_a_menu(self):
        target = self._replay_binary()
        if self.tiles_binary is not None and target == self.tiles_binary:
            self.skipTest(
                "HEADLESS-only inputless launch guard does not apply to tiles"
            )
        result = self.invoke()
        self.assert_rejected(result)
        self.assertIn("--replay-play", result.stderr)
        self.assertFalse(self.report.exists())

    def test_recording_cannot_replace_an_input_source(self):
        target = self._replay_binary()
        if self.tiles_binary is not None and target == self.tiles_binary:
            self.skipTest(
                "HEADLESS-only inputless launch guard does not apply to tiles"
            )
        recording = self.root / "recording.replay"
        result = self.invoke("--replay-record", recording)
        self.assert_rejected(result)
        self.assertIn("--replay-play", result.stderr)
        self.assertFalse(recording.exists())

    def test_malformed_recording_does_not_report_success(self):
        replay = self.root / "malformed.replay"
        replay.write_text(
            "CATA_REPLAY 999\nSEED 20261101\n", encoding="utf-8"
        )
        original = replay.read_bytes()
        result = self.invoke(
            "--replay-play", replay, "--replay-report", self.report
        )
        self.assert_rejected(result)
        self.assertEqual(replay.read_bytes(), original)
        self.assertFalse(self.report.exists())

    def test_menu_input_exhaustion_reports_incomplete(self):
        replay = self.root / "exhausted.replay"
        replay.write_text("CATA_REPLAY 1\nSEED 20261101\n"
                          "EV 3 0 1 32 0 0 - -\n", encoding="utf-8")
        original = replay.read_bytes()
        result = self.invoke(
            "--replay-play", replay, "--replay-report", self.report
        )
        self.assert_rejected(result)
        self.assertEqual(replay.read_bytes(), original)
        completion = json.loads(self.report.read_text(encoding="utf-8"))
        self.assertEqual(completion["status"], "incomplete")
        self.assertTrue(completion["input_failed"])
        self.assertEqual(completion["events_remaining"], 0)
        self.assertFalse(completion["quit_saved"])

    def test_json_validation_does_not_require_input(self):
        result = self.invoke_verify("--jsonverify")
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)

    def test_mod_validation_does_not_require_input(self):
        result = self.invoke_verify("--check-mods", "dda")
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)

    def test_tiles_binary_rejects_server_flag(self):
        if self.tiles_binary is None:
            self.skipTest("--tiles-binary not provided")
        result = subprocess.run(
            [str(self.tiles_binary), "--server"],
            cwd=self.basepath, env=self.environment, stdin=subprocess.DEVNULL,
            capture_output=True, text=True, timeout=30,
        )
        self.assertEqual(result.returncode, 2, result.stdout + result.stderr)
        self.assertIn("ccb_server", result.stderr)


class DedicatedServerCliTest(unittest.TestCase):
    headless_binary: Path
    server_binary: Path = None
    basepath: Path
    network_harness: Path = None

    def setUp(self):
        temporary = tempfile.TemporaryDirectory(prefix="ccb-server-cli-")
        self.addCleanup(temporary.cleanup)
        self.root = Path(temporary.name)
        self.user = self.root / "user"
        self.user.mkdir()
        self.environment = stripped_env()

    def _server_cmd(self, binary, use_server_flag, *arguments):
        prefix = [str(binary)]
        if use_server_flag:
            prefix.append("--server")
        return [*prefix, *map(str, arguments)]

    def _run_server_cli(self, binary, use_server_flag, *arguments, timeout=60):
        return subprocess.run(
            self._server_cmd(binary, use_server_flag, *arguments),
            cwd=self.basepath, env=self.environment, stdin=subprocess.DEVNULL,
            capture_output=True, text=True, timeout=timeout,
        )

    def test_headless_verify_and_help_cli(self):
        if self.headless_binary.name != "ccb_headless":
            self.skipTest("ccb_headless-specific CLI check")
        help_res = self._run_server_cli(self.headless_binary, False, "--help")
        self.assertEqual(help_res.returncode, 0, help_res.stderr)
        self.assertIn("--verify-only", help_res.stdout)

        data_dir = self.basepath / "data"
        for args in (
            ("--verify-only", "--seed", "20261207", "--turns", "5"),
            ("--jsonverify",),
            ("--check-mods", "ccb"),
        ):
            res = self._run_server_cli(
                self.headless_binary, False,
                "--datadir", data_dir, "--userdir", self.user, *args,
            )
            self.assertEqual(res.returncode, 0, res.stdout + res.stderr)

    def test_server_and_headless_parity_cli(self):
        targets = [(self.headless_binary, True)]
        if self.server_binary is not None:
            targets.insert(0, (self.server_binary, False))
        for idx, (binary, flag) in enumerate(targets):
            help_res = self._run_server_cli(binary, flag, "--help")
            self.assertEqual(help_res.returncode, 0, help_res.stderr)
            self.assertIn("--world", help_res.stdout)

            ver_res = self._run_server_cli(binary, flag, "--version")
            self.assertEqual(ver_res.returncode, 0, ver_res.stderr)
            self.assertIn("Dedicated Server", ver_res.stdout)

            bad_res = self._run_server_cli(binary, flag, "--port", "0")
            self.assertEqual(
                bad_res.returncode, 2, bad_res.stdout + bad_res.stderr
            )

            port = free_udp_port()
            world_name = f"srv_parity_{idx}"
            run_res = self._run_server_cli(
                binary, flag, "--world", world_name, "--create-world",
                "--mods", "ccb", "--bind", "127.0.0.1", "--port", port,
                "--datadir", self.basepath / "data", "--userdir", self.user,
                "--max-uptime-ticks", 1, "--tick-ms", 10,
            )
            self.assertEqual(
                run_res.returncode, 0, run_res.stdout + run_res.stderr
            )
            self.assertIn(
                f"ccb_server listening on 127.0.0.1:{port}", run_res.stdout
            )

    def test_server_exit_codes_and_empty_auto_shutdown(self):
        server_bin = self.server_binary or self.headless_binary
        use_flag = self.server_binary is None
        data_dir = self.basepath / "data"

        missing_res = self._run_server_cli(
            server_bin, use_flag, "--world", "missing_world_check",
            "--bind", "127.0.0.1", "--port", free_udp_port(),
            "--datadir", data_dir, "--userdir", self.user, "--tick-ms", 10,
        )
        self.assertEqual(
            missing_res.returncode, 4,
            missing_res.stdout + missing_res.stderr,
        )
        self.assertIn("does not exist", missing_res.stderr)

        with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as busy_sock:
            busy_sock.bind(("127.0.0.1", 0))
            busy_port = busy_sock.getsockname()[1]
            busy_res = self._run_server_cli(
                server_bin, use_flag, "--world", "srv_busy_port",
                "--create-world", "--mods", "ccb", "--bind", "127.0.0.1",
                "--port", busy_port, "--datadir", data_dir,
                "--userdir", self.user, "--max-uptime-ticks", 5,
                "--tick-ms", 10,
            )
            self.assertEqual(
                busy_res.returncode, 3, busy_res.stdout + busy_res.stderr
            )

        empty_res = self._run_server_cli(
            server_bin, use_flag, "--world", "srv_empty_shutdown",
            "--create-world", "--mods", "ccb", "--bind", "127.0.0.1",
            "--port", free_udp_port(), "--datadir", data_dir,
            "--userdir", self.user, "--exit-when-empty-after", 1,
            "--tick-ms", 15,
        )
        self.assertEqual(
            empty_res.returncode, 0, empty_res.stdout + empty_res.stderr
        )
        self.assertEqual(
            empty_res.stdout.count("Server empty for 1s; shutting down."), 1
        )

    def test_live_server_multi_client_resumption_and_sigint(self):
        if self.network_harness is None:
            self.skipTest("--network-harness not provided")
        server_bin = self.server_binary or self.headless_binary
        use_flag = self.server_binary is None

        ver_res = self._run_server_cli(server_bin, use_flag, "--version")
        self.assertEqual(ver_res.returncode, 0, ver_res.stderr)
        server_version = ver_res.stdout.strip().split()[-1]

        setup_port = free_udp_port()
        setup_res = self._run_server_cli(
            server_bin, use_flag, "--world", "e2e_world", "--create-world",
            "--mods", "ccb", "--bind", "127.0.0.1", "--port", setup_port,
            "--password", "secret", "--max-players", 4,
            "--datadir", self.basepath / "data", "--userdir", self.user,
            "--max-uptime-ticks", 1, "--tick-ms", 10,
        )
        self.assertEqual(
            setup_res.returncode, 0, setup_res.stdout + setup_res.stderr
        )
        save_dir = self.user / "save" / "e2e_world"
        fixture_dir = (
            self.basepath / "tests" / "data" / "master_v39_save_fixture"
        )
        p1_state = load_saved_player_state(fixture_dir, "ClientOne")
        p2_state = load_saved_player_state(fixture_dir, "ClientTwo")

        port = free_udp_port()
        stderr_log_path = self.root / "server.stderr.log"
        stderr_log = open(stderr_log_path, "w+", encoding="utf-8")
        proc = subprocess.Popen(
            self._server_cmd(
                server_bin, use_flag, "--world", "e2e_world",
                "--bind", "127.0.0.1", "--port", port, "--password", "secret",
                "--max-players", 4, "--datadir", self.basepath / "data",
                "--userdir", self.user, "--tick-ms", 15,
            ),
            cwd=self.basepath, env=self.environment, stdin=subprocess.PIPE,
            stdout=subprocess.PIPE, stderr=stderr_log,
            text=True, encoding="utf-8", bufsize=1,
        )
        peers = []
        try:
            sel = selectors.DefaultSelector()
            sel.register(proc.stdout, selectors.EVENT_READ)
            ready = False
            for _ in range(120):
                if sel.select(0.5):
                    line = proc.stdout.readline()
                    if not line:
                        break
                    if f"ccb_server listening on 127.0.0.1:{port}" in line:
                        ready = True
                        break
            sel.close()
            self.assertTrue(ready, "ccb_server did not reach listening state")

            for bad_ver, bad_pw, bad_mods, expected_code in [
                ("wrong-ver", "secret", "ccb", "version_mismatch"),
                (server_version, "secret", "ccb,no_npc_food", "mod_mismatch"),
                (server_version, "wrong-pw", "ccb", "wrong_password"),
            ]:
                rej = HarnessPeer(
                    self.network_harness, "client", port, "bad",
                    bad_pw, bad_ver, bad_mods, "127.0.0.1",
                )
                peers.append(rej)
                line = rej.read_line()
                self.assertIn(f'CODE "{expected_code}"', line, line)
                rej.close()
                peers.remove(rej)

            mods = ["ccb"]
            c_hash = compute_content_hash(mods)
            c1 = HarnessPeer(self.network_harness, "raw", port, "127.0.0.1")
            peers.append(c1)
            self.assertEqual(c1.read_line(), "READY")
            self.assertEqual(c1.command("send " + json.dumps({
                "type": "version_probe",
                "transport": "ccb-renet-2",
                "protocol_version": 2,
                "name": "ClientOne",
                "password": "secret",
                "version": server_version,
                "mods": mods,
                "content_hash": c_hash,
            })), "OK")
            w1 = c1.read_until(
                lambda m: m.get("type") == "welcome",
                label="version_probe.welcome",
            )
            self.assertFalse(w1["host_has_avatar"])
            world_id = w1["world_id"]

            def join_raw(peer, name, pid, secret, state_payload):
                self.assertEqual(peer.command("send " + json.dumps({
                    "type": "join",
                    "transport": "ccb-renet-2",
                    "protocol_version": 2,
                    "name": name,
                    "password": "secret",
                    "version": server_version,
                    "mods": mods,
                    "content_hash": c_hash,
                    "world_id": world_id,
                    "player_id": pid,
                    "resume_secret": secret,
                })), "OK")
                jw = peer.read_until(
                    lambda m: m.get("type") == "welcome",
                    label=f"{name}.welcome",
                )
                self.assertFalse(jw["resumed"])
                peer.read_until(
                    lambda m: m.get("type") == "player_create_request",
                    label=f"{name}.player_create_request",
                )
                self.assertEqual(peer.command("send " + json.dumps({
                    "action": "player_create", "player_state": state_payload,
                })), "OK")
                return peer.read_until(
                    lambda m: m.get("type") == "state" and "grant_seq" in m,
                    label=f"{name}.state",
                )

            s1 = join_raw(c1, "ClientOne", "1" * 32, "a" * 64, p1_state)
            self.assertFalse(s1["host_has_avatar"])
            self.assertEqual(s1["host_player"], "")

            c2 = HarnessPeer(self.network_harness, "raw", port, "127.0.0.1")
            peers.append(c2)
            self.assertEqual(c2.read_line(), "READY")
            s2 = join_raw(c2, "ClientTwo", "2" * 32, "b" * 64, p2_state)
            self.assertTrue(
                any(
                    p.get("name") == "ClientOne"
                    for p in s2.get("players", [])
                )
            )

            for idx, (peer, st) in enumerate(((c1, s1), (c2, s2)), start=1):
                grant_seq = st["grant_seq"]
                ack = None
                for _ in range(2):
                    self.assertEqual(peer.command("send " + json.dumps({
                        "type": "action", "action": "wait",
                        "grant_seq": grant_seq, "action_seq": idx,
                    })), "OK")
                    pkt = peer.read_until(
                        lambda m, g=grant_seq: (
                            m.get("type") == "action_ack" or
                            (
                                m.get("type") == "state" and
                                m.get("grant_seq", 0) > g
                            )
                        ),
                        label=f"wait_ack.{idx}",
                    )
                    if pkt.get("type") == "action_ack":
                        ack = pkt
                        break
                    grant_seq = pkt["grant_seq"]
                self.assertIsNotNone(
                    ack, "action_ack not received after grant_seq sync"
                )
                self.assertEqual(ack["status"], "applied")

            c1_resume = HarnessPeer(
                self.network_harness, "raw", port, "127.0.0.1"
            )
            peers.append(c1_resume)
            self.assertEqual(c1_resume.read_line(), "READY")
            self.assertEqual(c1_resume.command("send " + json.dumps({
                "type": "join",
                "transport": "ccb-renet-2",
                "protocol_version": 2,
                "name": "ClientOne",
                "password": "secret",
                "version": server_version,
                "mods": mods,
                "content_hash": c_hash,
                "world_id": world_id,
                "player_id": "1" * 32,
                "resume_secret": "a" * 64,
            })), "OK")
            resumed_w = c1_resume.read_until(
                lambda m: m.get("type") == "welcome", label="resume.welcome",
            )
            self.assertTrue(resumed_w["resumed"])
            resumed_s = c1_resume.read_until(
                lambda m: m.get("type") == "state" and "grant_seq" in m,
                label="resume.state",
            )
            self.assertEqual(resumed_s["self_player"], "1" * 32)
            c1.close()
            peers.remove(c1)

            proc.send_signal(signal.SIGINT)
            c1_resume.read_until(
                lambda m: m.get("type") == "server_shutdown",
                attempts=15,
                label="sigint.c1",
            )
            c2.read_until(
                lambda m: m.get("type") == "server_shutdown",
                attempts=15,
                label="sigint.c2",
            )
            rc = proc.wait(timeout=20)
            stderr_log.flush()
            err_txt = stderr_log_path.read_text(
                encoding="utf-8", errors="replace"
            )
            self.assertEqual(rc, 0, err_txt)
            self.assertTrue(
                (save_dir / f"mp_actor_{'1' * 32}.json").is_file()
            )
            self.assertTrue(
                (save_dir / f"mp_actor_{'2' * 32}.json").is_file()
            )
        finally:
            for peer in reversed(peers):
                peer.close()
            if proc.poll() is None:
                proc.kill()
                proc.wait()
            proc.stdout.close()
            stderr_log.close()
            if proc.stdin:
                proc.stdin.close()


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--binary", required=True, type=Path)
    parser.add_argument("--basepath", required=True, type=Path)
    parser.add_argument("--server-binary", type=Path, default=None)
    parser.add_argument("--network-harness", type=Path, default=None)
    parser.add_argument("--tiles-binary", type=Path, default=None)
    options, remaining = parser.parse_known_args()
    HeadlessCommandLineTest.binary = options.binary.resolve(strict=True)
    HeadlessCommandLineTest.basepath = options.basepath.resolve(strict=True)
    DedicatedServerCliTest.headless_binary = HeadlessCommandLineTest.binary
    DedicatedServerCliTest.basepath = HeadlessCommandLineTest.basepath
    if options.server_binary is not None:
        DedicatedServerCliTest.server_binary = (
            options.server_binary.resolve(strict=True)
        )
    if options.network_harness is not None:
        DedicatedServerCliTest.network_harness = (
            options.network_harness.resolve(strict=True)
        )
    if options.tiles_binary is not None:
        HeadlessCommandLineTest.tiles_binary = (
            options.tiles_binary.resolve(strict=True)
        )
    unittest.main(argv=[__file__, *remaining])
