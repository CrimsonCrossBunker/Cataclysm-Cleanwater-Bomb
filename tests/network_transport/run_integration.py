#!/usr/bin/env python3
"""Exercise CCB's real host/client adapters in separate processes."""
import argparse
import json
from pathlib import Path
import selectors
import shutil
import socket
import subprocess
import tempfile
import time


class Peer:
    def __init__(self, binary, logs, tag, *args):
        self.log = open(logs / (tag + '.log'), 'w', encoding='utf-8')
        self.process = subprocess.Popen([str(binary),
                                         *map(str,
                                              args)],
                                        stdin=subprocess.PIPE,
                                        stdout=subprocess.PIPE,
                                        stderr=self.log,
                                        text=True,
                                        encoding='utf-8',
                                        bufsize=1)
        self.selector = selectors.DefaultSelector()
        self.selector.register(self.process.stdout, selectors.EVENT_READ)

    def read(self, timeout=10):
        assert self.selector.select(timeout), 'subprocess response timeout'
        line = self.process.stdout.readline().rstrip('\n')
        assert line, f'subprocess exited: {self.process.poll()}'
        return line

    def command(self, command):
        self.process.stdin.write(command + '\n')
        self.process.stdin.flush()
        return self.read()

    def message(self):
        line = self.command('next')
        assert line.startswith('MESSAGE '), line
        return json.loads(line[len('MESSAGE '):])

    def close(self):
        if self.process.poll() is None:
            self.process.stdin.write('stop\n')
            self.process.stdin.flush()
            try:
                self.process.wait(timeout=8)
            except subprocess.TimeoutExpired:
                self.process.kill()
                self.process.wait()
                raise AssertionError('subprocess did not stop')
        self.selector.close()
        self.log.close()
        assert self.process.returncode == 0, self.process.returncode


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('binary', type=Path)
    parser.add_argument('--logs', type=Path, required=True)
    parser.add_argument('--incompatible-library', type=Path, required=True)
    args = parser.parse_args()
    binary = args.binary.resolve()
    args.logs.mkdir(parents=True, exist_ok=True)
    with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as sock:
        sock.bind(('127.0.0.1', 0))
        port = sock.getsockname()[1]
    peers = []
    results = []

    def start(tag, *options):
        peer = Peer(binary, args.logs, tag, *options)
        peers.append(peer)
        return peer

    try:
        with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as first, \
                socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as second:
            first.bind(('127.0.0.1', 0))
            second.bind(('127.0.0.1', 0))
            context_ports = [str(first.getsockname()[1]),
                             str(second.getsockname()[1])]
        with open(args.logs / 'contexts.log', 'w', encoding='utf-8') as log:
            contexts = subprocess.run(
                [str(binary), 'contexts', *context_ports],
                stdout=log, stderr=log, timeout=30)
        assert contexts.returncode == 0, (
            'session isolation failed; see contexts.log')
        results.extend(['independent_replication_baselines',
                        'reset_joins_owned_rust_worker',
                        'two_host_client_pairs_in_one_process',
                        'session_local_event_queues',
                        'retained_server_lease_does_not_retain_workers',
                        'other_session_survives_stop_and_reconnect',
                        'owned_welcome_updates'])
        host = start('host', 'host', port)
        assert host.read() == 'READY'
        assert host.command('competing-owner') == 'OK'
        for tag, password, version, reason in [
                ('password', 'wrong', 'abc', 'Wrong password'),
                ('version', '口令"\\', 'different', 'Version mismatch')]:
            bad = start(tag, 'client', port, 'player', password, version)
            response = bad.read()
            assert response.startswith(
                'ERROR ') and reason in response, response
            bad.close()
            results.append(tag + '_rejection')
        for tag, identity in [
                ('old_name_based_protocol', {}),
                ('missing_identity', {}),
                ('invalid_identity', {
                    'player_id': '../outside', 'resume_secret': 'a' * 64})]:
            invalid = start(tag, 'raw', port)
            assert invalid.read() == 'READY'
            packet = {
                'type': 'join',
                'transport': 'ccb-renet-2',
                'password': '口令"\\',
                'version': 'abc',
                'name': 'player',
                **identity}
            if tag == 'old_name_based_protocol':
                packet['transport'] = 'ccb-renet-1'
            assert invalid.command('send ' + json.dumps(packet)) == 'OK'
            reply = invalid.message()
            expected = (
                'Incompatible multiplayer transport'
                if tag == 'old_name_based_protocol' else 'identity required')
            assert reply['type'] == 'error' and expected in reply['message']
            assert host.command(
                'next') == 'EMPTY', 'invalid identity reached actor creation'
            invalid.close()
            results.append(tag + '_rejected_before_spawn')
        client = start('client', 'client', port, '玩家"\\',
                       '口令"\\', 'abc-dirty.123+SDL3')
        assert client.read() == 'READY'
        welcome = client.message()
        assert welcome['world'] == '测试世界"\\\n' and welcome['seed'] == 12345
        assert welcome['host_omt'] == [1, 2, 0]
        assert welcome['world_id'] == 'a' * 32
        assert client.command('pending-setup') == 'OK'
        assert client.command('competing-client') == 'OK'
        assert host.command('competing-client') == 'OK'
        results.extend(['pending_client_survives_initial_setup',
                        'independent_client_preserves_live_client_and_host'])
        assert host.command('next') == 'EMPTY', 'probe spawned a player'
        assert client.command('join-invalid') == 'OK'
        assert host.command(
            'next') == 'EMPTY', 'invalid local profile sent a join'
        assert client.command('join') == 'OK'
        event = host.command('next')
        assert event.startswith('EVENT 0 ') and int(
            event.split()[2]) > 0, event
        join_welcome = client.message()
        assert (join_welcome['type'] == 'welcome' and
                join_welcome['player_id'] == '1' * 32)
        assert 'resume_secret' not in join_welcome
        assert client.message()['type'] == 'player_joined'
        results.append('deferred_join_seed_unicode_and_peer_identity')
        raw = start('raw', 'raw', port)
        assert raw.read() == 'READY'
        large = {'type': 'state', 'data': 'x' * (96 * 1024)}
        assert host.command('send ' + json.dumps(large)) == 'OK'
        assert client.message() == large
        assert raw.command(
            'next') == 'EMPTY', 'unauthenticated peer received world data'
        results.extend(['compressed_96k_snapshot',
                       'authenticated_broadcast_only'])
        assert raw.command('send {"type":"action","action":"wait"}') == 'OK'
        assert raw.message()['type'] == 'error'
        raw.close()
        for sequence in range(8):
            packet = {'type': 'state', 'sequence': sequence}
            assert host.command('send ' + json.dumps(packet)) == 'OK'
        for sequence in range(8):
            assert client.message()['sequence'] == sequence
        results.append('ordered_state_delivery')
        action = {'type': 'action', 'action': 'wait'}
        assert client.command('send ' + json.dumps(action)) == 'OK'
        assert host.command('next').startswith('EVENT 2 ')
        companions = []
        for identity in ('2', '3'):
            companion = start('companion' + identity, 'raw', port)
            assert companion.read() == 'READY'
            packet = {
                'type': 'join',
                'transport': 'ccb-renet-2',
                'password': '口令"\\',
                'version': 'abc',
                'name': 'same name',
                'world_id': 'a' * 32,
                'player_id': identity * 32,
                'resume_secret': 'b' * 64}
            assert companion.command('send ' + json.dumps(packet)) == 'OK'
            assert host.command('next').startswith('EVENT 0 ')
            assert companion.message()['type'] == 'welcome'
            assert companion.message()['type'] == 'player_joined'
            assert client.message()['type'] == 'player_joined'
            for previous in companions:
                assert previous.message()['type'] == 'player_joined'
            companions.append(companion)
        full = start('full', 'client', port, 'player5', '口令"\\', 'abc')
        assert 'Server is full' in full.read()
        full.close()
        for companion in companions:
            assert companion.command('send ' + json.dumps(action)) == 'OK'
            assert host.command('next').startswith('EVENT 2 ')
        while companions:
            companions.pop().close()
            assert host.command('next').startswith('EVENT 1 ')
            assert client.message()['type'] == 'player_left'
            for remaining in companions:
                assert remaining.message()['type'] == 'player_left'
        results.append('three_remote_players_and_four_player_capacity')
        client.close()
        assert host.command('next').startswith(
            'EVENT 1 '), 'disconnect not delivered'
        reconnect = start('reconnect', 'client', port, '玩家"\\', '口令"\\', 'abc')
        assert reconnect.read() == 'READY'
        reconnect.message()
        reconnect.command('join')
        assert host.command('next').startswith('EVENT 0 ')
        assert reconnect.message()['type'] == 'welcome'
        assert reconnect.message()['type'] == 'player_joined'
        for _ in range(6):
            assert reconnect.command('world-reset') == 'STOPPED'
            assert host.command('next').startswith('EVENT 1 ')
            assert reconnect.command('reconnect-client') == 'READY'
            assert reconnect.message()['type'] == 'welcome'
            assert reconnect.command('pending-setup') == 'OK'
            assert reconnect.command('join') == 'OK'
            assert host.command('next').startswith('EVENT 0 ')
            assert reconnect.message()['type'] == 'welcome'
            assert reconnect.message()['type'] == 'player_joined'
        assert reconnect.command('world-reset') == 'STOPPED'
        assert host.command('next').startswith('EVENT 1 ')
        assert reconnect.command('destructor-client') == 'OK'
        assert host.command(
            'next') == 'EMPTY', 'destroyed pending probe spawned an actor'
        reconnect.close()
        results.extend(['same_process_six_client_world_replacements',
                        'pending_client_destructor_closes_transport'])
        queued = start('queued', 'client', port,
                       'pending actor', '口令"\\', 'abc')
        assert queued.read() == 'READY'
        queued.message()
        assert queued.command('join') == 'OK'
        assert host.command('await-queued') == 'QUEUED'
        queued.close()
        assert host.command('stop-session') == 'STOPPED'
        for _ in range(12):
            assert host.command('restart') == 'READY'
            assert host.command('stop-session') == 'STOPPED'
        assert host.command('restart') == 'READY'
        assert host.command(
            'next') == 'EMPTY', 'old event entered replacement session'
        assert host.command('destructor-restart') == 'READY'
        with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as occupied:
            occupied.bind(('127.0.0.1', 0))
            blocked_port = occupied.getsockname()[1]
            assert host.command(
                f'start-port {blocked_port}').startswith('ERROR ')
            assert host.command('restart') == 'READY'
        assert host.command('worker-failure') == 'READY'
        recovered = start('recovered', 'client', port,
                          'new session', '口令"\\', 'abc')
        assert recovered.read() == 'READY'
        assert recovered.message()['type'] == 'welcome'
        assert recovered.command('join') == 'OK'
        assert host.command('next').startswith('EVENT 0 ')
        assert recovered.message()['type'] == 'welcome'
        assert recovered.message()['type'] == 'player_joined'
        recovered.close()
        assert host.command('next').startswith('EVENT 1 ')
        results.extend(['independent_owned_hosts',
                        'same_process_12_rehosts_and_queue_reset',
                        'destructor_with_retained_lease',
                        'bind_failure_recovery',
                        'worker_failure_recovery_with_real_client'])
        rejected = start('owner-rejection', 'client',
                         port, 'player', '口令"\\', 'abc')
        assert rejected.read() == 'READY'
        assert rejected.message()['type'] == 'welcome'
        assert rejected.command('join') == 'OK'
        rejected_peer = int(host.command('next').split()[2])
        assert rejected.message()['type'] == 'welcome'
        assert rejected.message()['type'] == 'player_joined'
        assert host.command(f'reject {rejected_peer}') == 'OK'
        assert rejected.message() == {
            'type': 'error', 'message': 'Owner rejected player identity'}
        disconnect = host.command('next').split()
        assert disconnect[0:2] == ['EVENT', '1'] and int(
            disconnect[2]) == rejected_peer
        rejected.close()
        results.append('owner_admission_rejection_closes_worker_peer')
        host.close()
        host2 = start('rehost', 'host', port)
        assert host2.read() == 'READY'
        host2.close()
        results.append('disconnect_reconnect_same_port_rehost')

        # Incrementally fill one room, observing each planned capacity in
        # the same run. The 32nd remote can connect at the transport layer
        # but may never acquire an admission or enter the simulation queue.
        expanded = start('expanded-host', 'host', port, 32)
        assert expanded.read() == 'READY'
        guests = []
        admissions = set()
        checkpoints = (8, 16, 32)
        for number in range(1, 32):
            guest = start(f'expanded-guest{number}', 'raw', port)
            assert guest.read() == 'READY'
            packet = {
                'type': 'join',
                'transport': 'ccb-renet-2',
                'password': '口令"\\',
                'version': 'abc',
                'name': f'expanded-player{number}',
                'world_id': 'a' * 32,
                'player_id': f'{number:032x}',
                'resume_secret': 'b' * 64,
            }
            assert guest.command('send ' + json.dumps(packet)) == 'OK'
            event = expanded.command('next').split()
            assert event[:2] == ['EVENT', '0'], event
            assert event[2] not in admissions, event
            admissions.add(event[2])
            assert guest.message()['type'] == 'welcome'
            guests.append(guest)
            # Drain the admission notice on each client before a later join.
            for recipient in guests:
                assert recipient.message()['type'] == 'player_joined'
            if number + 1 in checkpoints:
                for recipient in guests:
                    assert recipient.command(
                        'send ' + json.dumps(action)
                    ) == 'OK'
                    assert expanded.command('next').startswith('EVENT 2 ')
                results.append(
                    f'{number + 1}_player_room_admission_and_actions'
                )
        excess = start('expanded-full', 'client', port,
                       'extra-player', '口令"\\', 'abc')
        response = excess.read()
        assert (
            'Server is full (32 players including the host)' in response
        ), response
        assert expanded.command('next') == 'EMPTY'
        excess.close()
        for guest in reversed(guests):
            guest.close()
            assert expanded.command('next').startswith('EVENT 1 ')
        expanded.close()
        unused = start('timeout', 'client', port, 'player', '', 'abc')
        begun = time.monotonic()
        assert 'Timed out' in unused.read()
        assert time.monotonic() - begun < 8
        unused.close()
        results.append('bounded_udp_handshake')

        # M1 extensions: protocol_version, mod_mismatch (order-preserving),
        # dedicated host_has_avatar=false capacity, bind_ip, duplicate_session,
        # keepalive ping/pong RTT, and server_shutdown.
        ded_host = start(
            'dedicated-host', 'host-opts', port, '127.0.0.1', 2, 0,
            'dda@1.0,mod_b@2.0',
        )
        assert ded_host.read() == 'READY'

        bad_proto = start('bad-proto', 'raw', port)
        assert bad_proto.read() == 'READY'
        bad_proto.command('send ' + json.dumps({
            'type': 'version_probe',
            'transport': 'ccb-renet-2',
            'protocol_version': 99,
            'password': '口令"\\',
            'version': 'abc',
            'name': 'p1'}))
        proto_reply = bad_proto.message()
        assert (
            proto_reply['type'] == 'reject' and
            proto_reply['code'] == 'protocol_mismatch'
        ), proto_reply
        bad_proto.close()
        results.append('protocol_version_rejection')

        for tag, mod_csv in [
                ('missing_mods', '-'),
                ('reordered_mods', 'mod_b@2.0,dda@1.0')]:
            bad_mod = start(
                tag, 'client', port, 'modder', '口令"\\', 'abc', mod_csv
            )
            resp = bad_mod.read()
            assert 'CODE "mod_mismatch"' in resp, resp
            bad_mod.close()
        results.append('order_preserving_mod_and_content_hash_validation')

        ded_c1 = start(
            'ded-c1', 'client', port, 'd1', '口令"\\', 'abc',
            'dda@1.0,mod_b@2.0',
        )
        assert ded_c1.read() == 'READY'
        w1 = ded_c1.message()
        assert w1['protocol_version'] == 2 and w1['host_has_avatar'] is False
        assert w1['max_players'] == 2 and w1['content_hash']
        assert ded_c1.command('join') == 'OK'
        assert ded_host.command('next').startswith('EVENT 0 ')
        assert ded_c1.message()['type'] == 'welcome'
        assert ded_c1.message()['type'] == 'player_joined'

        ded_raw = start('ded-raw', 'raw', port)
        assert ded_raw.read() == 'READY'
        dup_bad = {
            'type': 'join',
            'transport': 'ccb-renet-2',
            'protocol_version': 2,
            'password': '口令"\\',
            'version': 'abc',
            'name': 'dup',
            'mods': ['dda@1.0', 'mod_b@2.0'],
            'world_id': 'a' * 32,
            'player_id': '1' * 32,
            'resume_secret': 'f' * 64,
        }
        assert ded_raw.command('send ' + json.dumps(dup_bad)) == 'OK'
        dup_reply = ded_raw.message()
        assert (
            dup_reply['type'] == 'reject' and
            dup_reply['code'] == 'duplicate_session'
        ), dup_reply
        ded_raw.close()
        results.append('duplicate_session_wrong_secret_rejected')

        ded_c2_raw = start('ded-c2-raw', 'raw', port)
        assert ded_c2_raw.read() == 'READY'
        join2 = {
            'type': 'join',
            'transport': 'ccb-renet-2',
            'protocol_version': 2,
            'password': '口令"\\',
            'version': 'abc',
            'name': 'd2',
            'mods': ['dda@1.0', 'mod_b@2.0'],
            'world_id': 'a' * 32,
            'player_id': '2' * 32,
            'resume_secret': 'b' * 64,
        }
        assert ded_c2_raw.command('send ' + json.dumps(join2)) == 'OK'
        assert ded_host.command('next').startswith('EVENT 0 ')
        w2 = ded_c2_raw.message()
        assert w2['type'] == 'welcome' and w2['resumed'] is False
        assert ded_c2_raw.message()['type'] == 'player_joined'
        assert ded_c1.message()['type'] == 'player_joined'

        ded_full = start(
            'ded-full', 'client', port, 'd3', '口令"\\', 'abc',
            'dda@1.0,mod_b@2.0',
        )
        full_resp = ded_full.read()
        assert 'CODE "server_full"' in full_resp, full_resp
        ded_full.close()
        results.append('dedicated_server_full_room_capacity')

        # Valid-secret duplicate session cleanly resumes and retires stale.
        ded_c2_resume = start('ded-c2-resume', 'raw', port)
        assert ded_c2_resume.read() == 'READY'
        assert ded_c2_resume.command('send ' + json.dumps(join2)) == 'OK'
        # Stale disconnect first, resumed connect second.
        assert ded_host.command('next').startswith('EVENT 1 ')
        assert ded_host.command('next').startswith('EVENT 0 ')
        w2_res = ded_c2_resume.message()
        assert (
            w2_res['type'] == 'welcome' and w2_res['resumed'] is True
        ), w2_res
        assert ded_c2_resume.message()['type'] == 'player_joined'
        assert ded_c1.message()['type'] == 'player_left'
        assert ded_c1.message()['type'] == 'player_joined'
        ded_c2_raw.close()
        results.append('duplicate_session_valid_secret_resumes')

        # Keepalive ping/pong RTT check (2000ms interval on server).
        time.sleep(2.2)
        ping_msg = ded_c2_resume.message()
        assert (
            ping_msg['type'] == 'ping' and
            'seq' in ping_msg and
            'host_ms' in ping_msg
        ), ping_msg
        assert ded_c2_resume.command('send ' + json.dumps({
            'type': 'pong',
            'seq': ping_msg['seq'],
            'host_ms': ping_msg['host_ms']})) == 'OK'
        time.sleep(0.1)
        pings_resp = ded_host.command('pings')
        pings_parts = pings_resp.split()
        assert (
            pings_parts[0] == 'PINGS' and int(pings_parts[1]) >= 1
        ), pings_resp
        rtt_values = [int(item.split(':', 1)[1]) for item in pings_parts[2:]]
        assert len(rtt_values) == int(pings_parts[1]), pings_resp
        assert any(rtt >= 0 for rtt in rtt_values), pings_resp
        results.append('keepalive_ping_pong_rtt')

        assert ded_host.command('shutdown Maintenance') == 'STOPPED'
        saw_shutdown = False
        for _ in range(5):
            m = ded_c1.message()
            if m.get('type') == 'server_shutdown':
                assert m['reason'] == 'Maintenance'
                saw_shutdown = True
                break
        assert saw_shutdown, 'client did not observe server_shutdown'
        ded_c1.close()
        ded_c2_resume.close()
        ded_host.close()
        results.append('graceful_server_shutdown_notice')

        with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as s32:
            s32.bind(('127.0.0.1', 0))
            full32_port = s32.getsockname()[1]
        full32_host = start(
            'full32-host', 'host-opts', full32_port, '127.0.0.1', 32, 0
        )
        assert full32_host.read() == 'READY'
        full32_peers = []
        for idx in range(1, 33):
            rp = start(f'full32-p{idx}', 'raw', full32_port)
            assert rp.read() == 'READY'
            join_pkt = {
                'type': 'join',
                'transport': 'ccb-renet-2',
                'protocol_version': 2,
                'password': '口令"\\',
                'version': 'abc',
                'name': f'p{idx}',
                'world_id': 'a' * 32,
                'player_id': f'{idx:032x}',
                'resume_secret': 'b' * 64,
            }
            assert rp.command('send ' + json.dumps(join_pkt)) == 'OK'
            assert full32_host.command('next').startswith('EVENT 0 ')
            w_msg = rp.message()
            assert w_msg['type'] == 'welcome', w_msg
            full32_peers.append(rp)
        p33 = start(
            'full32-p33', 'client', full32_port, 'p33', '口令"\\', 'abc'
        )
        p33_resp = p33.read()
        assert 'CODE "server_full"' in p33_resp, p33_resp
        p33.close()
        for rp in full32_peers:
            rp.close()
        full32_host.close()
        results.append('max_players_32_rejects_33rd_client_server_full')

        if socket.has_ipv6:
            v6_port = None
            try:
                with socket.socket(socket.AF_INET6, socket.SOCK_DGRAM) as s6:
                    s6.bind(('::1', 0))
                    v6_port = s6.getsockname()[1]
            except OSError:
                v6_port = None
            if v6_port is not None:
                v6_host = start('v6-host', 'host-opts', v6_port, '::1', 4, 0)
                assert v6_host.read() == 'READY'
                v6_c1 = start(
                    'v6-c1', 'client', v6_port, 'v6p1',
                    '口令"\\', 'abc', '-', '::1',
                )
                assert v6_c1.read() == 'READY'
                v6_probe_welcome = v6_c1.message()
                assert v6_probe_welcome['type'] == 'welcome'
                assert v6_c1.command('join') == 'OK'
                assert v6_host.command('next').startswith('EVENT 0 ')
                v6_join_welcome = v6_c1.message()
                assert (
                    v6_join_welcome['type'] == 'welcome' and
                    v6_join_welcome['resumed'] is False
                )
                assert v6_c1.message()['type'] == 'player_joined'
                assert (
                    v6_c1.command('send {"type":"action","move":"n"}') == 'OK'
                )
                assert v6_host.command('next').startswith('EVENT 2 ')
                assert (
                    v6_host.command('send {"type":"state","tick":1}') == 'OK'
                )
                v6_state = v6_c1.message()
                assert v6_state == {'type': 'state', 'tick': 1}, v6_state
                v6_c1.close()
                v6_host.close()
                results.append('ipv6_loopback_handshake_and_exchange')

        with tempfile.TemporaryDirectory(prefix='ccb-loader-') as temporary:
            temporary = Path(temporary)
            isolated = temporary / binary.name
            shutil.copy2(binary, isolated)
            missing = subprocess.run([str(isolated),
                                      'client',
                                      str(port),
                                      'player',
                                      '',
                                      'abc'],
                                     capture_output=True,
                                     text=True,
                                     timeout=8,
                                     check=True)
            assert missing.stdout.startswith('ERROR '), missing.stdout
            shutil.copy2(args.incompatible_library, temporary /
                         args.incompatible_library.name)
            incompatible = subprocess.run(
                [str(isolated), 'client', str(port), 'player', '', 'abc'],
                capture_output=True, text=True, timeout=8, check=True)
            assert 'incompatible CCB co-op ABI' in incompatible.stdout, (
                incompatible.stdout)
        results.append('missing_runtime_and_incompatible_abi')

        print(json.dumps({'passed': results, 'count': len(
            results)}, ensure_ascii=False, indent=2))
    finally:
        for peer in reversed(peers):
            if peer.process.poll() is None:
                peer.close()


if __name__ == '__main__':
    main()
