"""Two real games play network matches against each other on this machine, through a proxy that
delays, reorders and drops their packets."""
import hashlib
import json
import os
from pathlib import Path
import re
import shutil
import socket
import subprocess
import tempfile
import unittest

from tests.native import NativeTest
from tests.test_launcher_settings import synthetic_gdc_ips
from tests.udp_proxy import UdpProxy

A, DOWN, START = 0x100, 0x20, 0x08
RECEIVED = Path('saves/netplay/received')


def tap(ticks, pad=A, hold=4):
    return [(tick, tick + hold - 1, pad) for tick in ticks]


def hole(width=12, height=12, row=5, tee=4, foes=(5, 6)):
    """A flat field with Kirby and the foes in one line, so that a plain shot wins it."""
    cells = bytearray()
    for y in range(height):
        for x in range(width):
            land = 0 < x < width - 1 and 0 < y < height - 1
            thing = 12 if (x, y) == (tee, row) else 0x40 if y == row and x in foes else 0
            cells += bytes((land, 0, thing if land else 0))
    return b'KDCH' + bytes((1, width, height, 0)) + bytes(cells)


def course(name, holes):
    """The .kdccourse file of these holes."""
    data = b'KDCC\x01\0\0\0' + name.encode().ljust(24, b'\0')
    for number in range(8):
        body = holes[number] if number < len(holes) else b''
        data += len(body).to_bytes(4, 'little') + body
    return data


def free_port():
    with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as probe:
        probe.bind(('127.0.0.1', 0))
        return probe.getsockname()[1]


class Peer:
    def __init__(self, directory):
        self.directory = directory
        self.log = (directory / 'game.log').read_text(errors='replace')
        frames = directory / 'netplay-frames.txt'
        self.frames, self.desyncs, self.corrected = [], None, 0
        if frames.is_file():
            *lines, last = frames.read_text().splitlines()
            self.frames = [line.split() for line in lines]
            _, desyncs, _, corrected = last.split()
            self.desyncs, self.corrected = int(desyncs), int(corrected)
            self.wram = (directory / 'netplay-wram.bin').read_bytes()

    def holes(self):
        return [int(frame[3]) for frame in self.frames]

    def files(self):
        return {str(path.relative_to(self.directory)) for path in self.directory.rglob('*') if path.is_file()}


@unittest.skipUnless(os.environ.get('KDC_TEST_NETPLAY') == '1', 'set KDC_TEST_NETPLAY=1; needs a ROM and a build')
class NetplayLoopbackTest(NativeTest):
    WAN = {'delay': 0.01, 'jitter': 0.04, 'loss': 0.02}
    SAVE = bytes(range(256)) * 32          # an ordinary save that no match may touch

    def setUp(self):
        self.rom = self.usa_rom()
        build = self.host_build()
        self.game = build / ('KirbyDreamCourseRecomp.exe' if os.name == 'nt' else 'KirbyDreamCourseRecomp')
        if 'KDC_EXPERIMENTAL_STATE' not in (build / 'build.ninja').read_text(errors='replace'):
            self.skipTest('Requires the build with save states: python tools/setup.py')
        kept = os.environ.get('KDC_NETPLAY_LOOPBACK_OUT')
        self.root = Path(kept) / self._testMethodName if kept else Path(tempfile.mkdtemp())
        if kept:
            shutil.rmtree(self.root, ignore_errors=True)
        else:
            self.addCleanup(shutil.rmtree, self.root, ignore_errors=True)

    def play(self, stop, presses=((), ()), settings=('', ''), files=({}, {}), timeout=180, host=0,
             screens=None, **network):
        """One match up to a tick. Returns both peers, however it ended."""
        processes, ports = [], [free_port(), free_port()]
        with UdpProxy(**network) as proxy:
            proxy.peers = [('127.0.0.1', port) for port in ports]
            try:
                for slot in (0, 1):
                    folder = self.root / f'peer{slot}'
                    (folder / 'saves').mkdir(parents=True)
                    # Its files belong next to the program.
                    game = folder / self.game.name
                    shutil.copy2(self.game, game)
                    (folder / 'saves/save.srm').write_bytes(self.SAVE)
                    (folder / 'kdc-settings.ini').write_text('version = 1\n' + settings[slot])
                    for name, data in files[slot].items():
                        (folder / name).parent.mkdir(parents=True, exist_ok=True)
                        (folder / name).write_bytes(data)
                    script = ''.join(f'{first} {last} {pad:x}\n' for first, last, pad in presses[slot])
                    (folder / 'pads.txt').write_text(script + f'stop {stop}\n')
                    env = {key: value for key, value in os.environ.items()
                           if not key.startswith(('SNES_', 'RNET_', 'RBE_', 'SDL_', 'KDC_'))}
                    env |= {
                        'SDL_VIDEODRIVER': 'dummy', 'SDL_AUDIODRIVER': 'dummy',
                        'SNES_NETPLAY': '1', 'SNES_NET_SLOT': str(slot), 'SNES_NET_SLOTS': '2',
                        'SNES_NET_ROOM_HOST': str(int(slot == host)),
                        'SNES_NET_INPUT_PLAYER': str(slot), 'SNES_NET_DELAY': '2',
                        'SNES_NET_MODE': 'rollback', 'SNES_RB_PREDICTION': '12',
                        # No more input delay than this, so that late packets cost rollbacks.
                        'RBE_RB_AUTO_DELAY': '0',
                        'SNES_NET_TRANSPORT': 'udp', 'SNES_NET_SESSION_ID': '258',
                        'SNES_NET_BIND': f'127.0.0.1:{ports[slot]}',
                        'SNES_NET_PEER': f'127.0.0.1:{proxy.ports[slot]}',
                        'KDC_NETPLAY_SCRIPT': 'pads.txt',
                    }
                    if screens:
                        (folder / 'screens.txt').write_text(screens[slot])
                        env['KDC_SCREEN_SCRIPT'] = 'screens.txt'
                    with (folder / 'game.log').open('w') as log:
                        processes.append(subprocess.Popen([str(game), str(self.rom)], cwd=folder, env=env,
                                                          stdout=log, stderr=log))
                for process in processes:
                    try:
                        process.wait(timeout)
                    except subprocess.TimeoutExpired:
                        pass                # the missing results say so
            finally:
                for process in processes:
                    if process.poll() is None:
                        process.kill()
                    process.wait()
        for slot in (0, 1):
            self.assertEqual((self.root / f'peer{slot}/saves/save.srm').read_bytes(), self.SAVE)
        return [Peer(self.root / f'peer{slot}') for slot in (0, 1)]

    def in_step(self, peers, stop):
        for peer in peers:
            self.assertEqual(len(peer.frames), stop, peer.log[-3000:])
            self.assertEqual(peer.desyncs, 0, peer.log[-3000:])
            # The games would go on, each with a memory of its own.
            self.assertNotRegex(peer.log, r'episode refused|correction LOST|DESYNC')
        self.assertGreater(sum(peer.corrected for peer in peers), 0, 'the network caused no rollback')
        first, second = peers
        differing = next((a for a, b in zip(first.frames, second.frames) if a != b), None)
        self.assertIsNone(differing, 'the memory of the two games differs from this frame on')
        self.assertEqual(first.wram, second.wram)

    # Past the two screens before a two-player course, and one shot by whoever's turn it is.
    TO_THE_TEE = tap([450, 560]) + tap([920, 950, 980], DOWN) + tap([1010])

    # Buttons that do nothing here, pressed often, so that a late packet means a wrong guess.
    @staticmethod
    def fidget(first, last):
        return tap(range(first, last, 7), 0x800, hold=3)

    @staticmethod
    def shot(tick):
        return tap([tick, tick + 95, tick + 119], hold=2)

    def agreed(self, peers, course, characters='kirby against kirby'):
        lines = [re.findall(r'^Netplay: match agreed .*$', peer.log, re.M) for peer in peers]
        self.assertEqual(lines[0], lines[1], peers[0].log[-2000:])
        self.assertRegex(lines[0][0], rf'\([0-9a-f]{{8}}\): {re.escape(course)}; {characters}$')

    def refused(self, peers, host, guest):
        for peer, reason in zip(peers, (host, guest)):
            self.assertIn(f'match refused ({reason})', peer.log)
            self.assertEqual(peer.frames, [])

    def test_a_solo_course_with_a_character_each(self):
        """The players choose apart from each other, and both games play the same pair. The host
        sits in the second seat, and only the host's course counts."""
        character = 'characters = on\nplayer1_character = {}\n'
        shots = self.shot(1300)
        peers = self.play(1500, (self.TO_THE_TEE + shots, self.fidget(200, 1200) + shots),
                          ('netplay_course = solo:3\n' + character.format('korby'),
                           'netplay_course = solo:1\n' + character.format('kippy')), host=1, **self.WAN)
        self.agreed(peers, 'Solo course 1', 'korby against kippy')
        self.in_step(peers, 1500)
        self.assertEqual(peers[0].frames[-1][2:], ['16', '0'])
        self.assertNotEqual(peers[0].wram[0x8b90:0x8b92], b'\0\0', 'the hole is loaded')
        self.assertGreater(sum(peer.corrected for peer in peers), 0, 'the network caused no rollback')

    def test_choosing_characters_on_the_screen(self):
        """The match waits for both players, however long each takes."""
        peers = self.play(700, (self.fidget(200, 600), self.fidget(200, 600)),
                          ('netplay_course = solo:3\ncharacters = on\n', 'characters = on\n'),
                          screens=('+30 right\n+60 confirm\n', '+30 right\n+50 right\n+400 confirm\n'), **self.WAN)
        self.agreed(peers, 'Solo course 3', 'kurvy against kippy')          # one and two steps from Korby
        self.in_step(peers, 700)
        for peer, chosen in zip(peers, ('kurvy', 'kippy')):
            self.assertIn(f'player1_character = {chosen}', (peer.directory / 'kdc-settings.ini').read_text())

    def test_an_editor_course_is_sent_and_played_into_its_second_hole(self):
        """The guest has no course. A cup and a change of hole happen among rollbacks."""
        made = course('../../Loop', [hole(), hole(row=6)])
        shots = self.shot(1500) + self.shot(2950)
        # Player 2 begins and wins the hole, so player 1 only waits.
        peers = self.play(3400, (self.TO_THE_TEE + self.fidget(1300, 3300), shots), ('netplay_course = file:1\n', ''),
                          ({'course-01.kdccourse': made}, {}), **self.WAN)
        self.agreed(peers, '.. .. Loop')         # not a path
        self.in_step(peers, 3400)
        self.assertEqual(sorted(set(peers[0].holes())), [0, 1])
        # Corrections at the shot, the cup, the results and in the second hole.
        corrected = [int(tick) for peer in peers for tick in re.findall(r'RB committed epoch=\d+ span=(\d+)', peer.log)]
        change = peers[0].holes().index(1)
        for first, last in ((1500, 2000), (2000, change), (change, 3400)):
            self.assertTrue([tick for tick in corrected if first <= tick < last], (first, last, corrected))
        received = RECEIVED / (hashlib.sha256(made).hexdigest() + '.kdccourse')
        host, guest = peers
        self.assertEqual((guest.directory / received).read_bytes(), made)
        self.assertFalse((host.directory / RECEIVED).exists())
        # One hole each, though its end was played more than once; the winner is player 2's.
        careers = [json.loads((peer.directory / 'stats.json').read_text()) for peer in peers]
        self.assertEqual([career['holes'] for career in careers], [1, 1])
        self.assertEqual([career['shots'] for career in careers], [1, 1])
        # Nothing among the guest's own courses, neither before nor after.
        self.assertEqual([name for name in guest.files() if name.endswith(('.kdccourse', '.ips'))],
                         [received.as_posix()])

    def test_the_games_own_menus(self):
        menus = tap([500], START) + tap([660, 690], DOWN) + tap([720, 840, 1000, 1100])
        peers = self.play(1500, (menus, self.fidget(200, 1200)), **self.WAN)
        self.agreed(peers, '2P courses')
        self.in_step(peers, 1500)

    def test_a_pack_both_players_have(self):
        pack = synthetic_gdc_ips()
        name = f'netplay_course = pack:{hashlib.sha256(pack).hexdigest()}:2\n'
        peers = self.play(1200, (self.TO_THE_TEE, self.fidget(200, 1200)), (name, ''),
                          ({'courses/one.ips': pack}, {'courses/other name.ips': pack}), **self.WAN)
        self.in_step(peers, 1200)
        self.assertEqual(peers[0].frames[-1][2:], ['16', '0'])
        self.assertNotEqual(peers[0].wram[0x8b90:0x8b92], b'\0\0', 'the hole is loaded')

    def test_a_pack_only_the_host_has(self):
        pack = synthetic_gdc_ips()
        name = f'netplay_course = pack:{hashlib.sha256(pack).hexdigest()}:2\n'
        # The other pack has the same name but one different byte.
        other = pack.replace(b'\x9a\x8d\x7e', b'\x9b\x8d\x7e')
        self.assertNotEqual(pack, other)
        peers = self.play(1200, settings=(name, ''), files=({'courses/a.ips': pack}, {'courses/a.ips': other}),
                          delay=0.01, loss=0.02)
        self.assertRegex(peers[0].log, r"match refused \(The other player doesn't have the same file for \"[^\"]+\"\.")
        self.assertRegex(peers[1].log, r"match refused \(You don't have the host's course pack \"[^\"]+\"\.")
        self.assertEqual([peer.frames for peer in peers], [[], []])

    def test_an_unfinished_course_starts_no_match(self):
        made = course('No tee', [hole(tee=-1)])
        peers = self.play(1200, settings=('netplay_course = file:1\n', ''),
                          files=({'course-01.kdccourse': made}, {}), delay=0.01)
        self.refused(peers, 'The course "No tee" can\'t be used. Choose another netplay course under Mods.',
                     "The host's course can't be used. Ask the host to choose another one.")
        self.assertFalse((peers[1].directory / RECEIVED).exists())


if __name__ == '__main__':
    unittest.main()
