"""Discord sign-in survives the lobby going briefly unreachable while the player approves it."""
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
import json
import os
from pathlib import Path
import shutil
import socket
import subprocess
import sys
import tempfile
import threading
import unittest

ROOT = Path(__file__).resolve().parents[1]


class NetplaySignInTest(unittest.TestCase):
    def build_probe(self, directory):
        framework = Path(os.environ.get('SNESRECOMP_ROOT', ROOT / 'local/guarded-framework'))
        net = framework / 'lib/recomp-net'
        compiler = shutil.which('gcc')
        if not compiler or not (net / 'src/auth/rnet_auth.c').exists():
            self.skipTest('Requires GCC and the patched pinned framework')
        executable = Path(directory) / 'signin-probe.exe'
        command = [compiler, '-std=c11', '-O1', f'-I{net / "include"}', f'-I{net / "src"}',
                   str(ROOT / 'tests/netplay_signin_probe.c'), str(net / 'src/auth/rnet_auth.c'),
                   str(net / 'src/auth/rnet_sha256.c'), str(net / 'src/platform/rnet_platform.c'),
                   '-o', str(executable)]
        if sys.platform == 'win32':
            command += ['-lws2_32', '-lbcrypt', '-liphlpapi']
        else:
            # recomp-net's own Unix build defines these; strict C11 hides getaddrinfo and timeval.
            command += ['-D_POSIX_C_SOURCE=200809L', '-D_DEFAULT_SOURCE', '-pthread']
        compiled = subprocess.run(command, capture_output=True, text=True, timeout=120)
        self.assertEqual(compiled.returncode, 0, compiled.stdout + compiled.stderr)
        return executable

    def test_poll_keeps_waiting_when_the_lobby_is_briefly_unreachable(self):
        # Android blocks a backgrounded app's network while the player is in the
        # browser approving the sign-in. The first polls fail at the socket level.
        polls = []

        class Handler(BaseHTTPRequestHandler):
            def do_POST(self):
                self.rfile.read(int(self.headers.get('Content-Length', '0')))
                if self.path == '/auth/discord/start':
                    body = {'url': 'https://example.invalid/authorize', 'code': 'fixture'}
                elif self.path == '/auth/discord/poll':
                    polls.append(self.path)
                    if len(polls) <= 3:
                        self.connection.shutdown(socket.SHUT_RDWR)
                        return
                    body = {'session': 'fixture-session', 'handle': 'fixture-player',
                            'discord_username': 'fixture-player'}
                else:
                    self.send_error(404)
                    return
                data = json.dumps(body).encode()
                self.send_response(200)
                self.send_header('Content-Length', str(len(data)))
                self.send_header('Connection', 'close')
                self.end_headers()
                self.wfile.write(data)

            def log_message(self, *args):
                pass

        server = ThreadingHTTPServer(('127.0.0.1', 0), Handler)
        worker = threading.Thread(target=server.serve_forever, daemon=True)
        worker.start()
        try:
            with tempfile.TemporaryDirectory(prefix='kdc-signin-') as directory:
                probe = self.build_probe(directory)
                result = subprocess.run(
                    [str(probe), f'ws://127.0.0.1:{server.server_port}', str(Path(directory) / 'secret')],
                    cwd=directory, capture_output=True, text=True, timeout=60)
                self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
                self.assertIn('signed in as fixture-player', result.stdout)
                self.assertEqual(len(polls), 4)
        finally:
            server.shutdown()
            server.server_close()
            worker.join(timeout=2)


if __name__ == '__main__':
    unittest.main()
