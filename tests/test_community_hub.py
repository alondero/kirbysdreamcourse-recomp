"""The community courses: what a catalog may say, and a download from a server in this process."""
from functools import partial
import hashlib
from http.server import SimpleHTTPRequestHandler, ThreadingHTTPServer
import json
import subprocess
import tempfile
import threading

from tests.native import ROOT
from tests.real_game import RealGame

HOLE = ROOT / 'examples/two-enemies/hole-01.kdchole'
TITLE = {'script.txt': b'wait 319\npress start 2\n'}


class Server:
    """Keeps the paths that were asked for. /moved leads to the catalog, over plain http."""
    def __init__(self, folder):
        self.asked = []
        asked = self.asked

        class Handler(SimpleHTTPRequestHandler):
            def do_GET(self):
                asked.append(self.path)
                if self.path == '/moved':
                    self.send_response(302)
                    self.send_header('Location', '/catalog.json')
                    self.end_headers()
                elif self.path == '/endless':
                    self.send_response(200)
                    self.end_headers()
                    try:
                        while True:
                            self.wfile.write(b' ' * 65536)
                    except OSError:
                        pass
                else:
                    super().do_GET()

            def log_message(self, *_):
                pass

        self.http = ThreadingHTTPServer(('127.0.0.1', 0), partial(Handler, directory=str(folder)))
        self.root = f'http://127.0.0.1:{self.http.server_port}'
        threading.Thread(target=self.http.serve_forever, daemon=True).start()

    def close(self):
        self.http.shutdown()
        self.http.server_close()


class CommunityHubTest(RealGame):
    def setUp(self):
        pass

    def test_catalogs(self):
        build = self.host_build()
        program = next(build.glob('KirbyDreamCourseRecomp*'), None)
        code = [subprocess.run([str(program), '--share-encode', str(HOLE)], capture_output=True, text=True,
                               check=True).stdout.strip()] if program else []
        with tempfile.TemporaryDirectory() as directory:
            executable = self.build(directory, 'community_hub_test', 'src/community_hub.c', 'src/pack_reader.c',
                                    'src/course_share_code.c', 'src/hole_editor.c', 'src/editor_map.c',
                                    'runner/host_paths.c')
            self.execute(executable, *code, cwd=directory)

    def visit(self, address, *screen, on=1):
        config = f'EnableCommunityHub = {on}\nCatalogUrl = {address}\n'.encode()
        return dict(frames=520, files=dict(TITLE, **{'community.ini': config}), arguments=['--script', 'script.txt'],
                    screen=['480 community', *screen])

    def test_download(self):
        RealGame.setUp(self)
        web = self.home / 'web'
        (web / 'c').mkdir(parents=True)
        hole = HOLE.read_bytes()
        course = (b'KDCC\x01\0\0\0' + b'Two enemies'.ljust(24, b'\0') + len(hole).to_bytes(4, 'little') + hole + bytes(28))
        (web / 'c/two.kdccourse').write_bytes(course)
        (web / 'c/broken.kdccourse').write_bytes(course[:-1])
        good = dict(id='two-enemies', title='Two enemies', author='A', file='c/two.kdccourse',
                    sha256=hashlib.sha256(course).hexdigest())
        entries = [good, dict(good, id='wrong-hash', sha256='0' * 64),
                   dict(good, id='broken', file='c/broken.kdccourse', sha256=hashlib.sha256(course[:-1]).hexdigest()),
                   dict(good, id='../../evil'), dict(good, id='evil', file='../../../evil'),
                   dict(good, id='evil', file='/etc/passwd')]
        (web / 'catalog.json').write_text(json.dumps(dict(version=1, name='Test', courses=entries)))
        (web / 'broken.json').write_text('{"version":1,"courses":[')
        server = Server(web)
        self.addCleanup(server.close)

        off = self.play(**self.visit(server.root + '/catalog.json', '+90 back', on=0))
        self.assertEqual(server.asked, [], 'nothing is asked while it is off')
        self.assertFalse((off.folder / 'courses').exists())
        idle = self.play(700, files={'community.ini': f'EnableCommunityHub = 1\nCatalogUrl = {server.root}/x\n'.encode()})
        self.assertEqual(server.asked, [], 'nor before the page is opened')
        self.assertNotIn('Community', idle.log)

        got = self.play(**self.visit(server.root + '/catalog.json', '+180 confirm', '+400 down', '+405 confirm',
                                     '+600 down', '+605 confirm', '+800 back'))
        self.assertIn('Community: 3 courses, 3 refused', got.log)
        self.assertIn('Community: installed two-enemies', got.log)
        self.assertIn('not what the catalog promised', got.log)
        self.assertIn('That course file is damaged', got.log)
        kept = sorted(p.relative_to(got.folder).as_posix() for p in (got.folder / 'courses').rglob('*') if p.is_file())
        self.assertEqual(kept, ['courses/community/two-enemies.ips', 'courses/community/two-enemies.kdccourse'])
        self.assertEqual((got.folder / kept[1]).read_bytes(), course)
        self.assertEqual(server.asked, ['/catalog.json', '/c/two.kdccourse', '/c/two.kdccourse', '/c/broken.kdccourse'])
        # The next start finds it.
        again = self.play(400, files={kept[0]: (got.folder / kept[0]).read_bytes()})
        self.assertNotIn('Community', again.log)

        for address, reason in (('/moved', 'could not be reached'), ('/none', 'could not be reached'),
                                ('/broken.json', 'has no course catalog'), ('/endless', 'could not be reached')):
            run = self.play(**self.visit(server.root + address, '+240 back'))
            self.assertIn(reason, run.log, address)
        self.assertEqual(server.asked.count('/catalog.json'), 1, 'a redirect may not leave https')


if __name__ == '__main__':
    import unittest
    unittest.main()
