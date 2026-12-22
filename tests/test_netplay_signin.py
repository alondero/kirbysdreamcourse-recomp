"""Discord sign-in survives the lobby going briefly unreachable while the player approves it."""
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
import json
from pathlib import Path
import socket
import subprocess
import sys
import tempfile
import threading
import unittest

from tests.native import NativeTest

ROOT = Path(__file__).resolve().parents[1]


class NetplaySignInTest(NativeTest):
    def build_probe(self, directory):
        net = self.framework() / 'lib/recomp-net'
        libraries = ['-lws2_32', '-lbcrypt', '-liphlpapi'] if sys.platform == 'win32' else []
        return self.build(directory, 'netplay_signin_probe', net / 'src/auth/rnet_auth.c',
                          net / 'src/auth/rnet_sha256.c', net / 'src/platform/rnet_platform.c',
                          libraries=libraries, strict=False, flags=['-O1'],
                          includes=[net / 'include', net / 'src'])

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
