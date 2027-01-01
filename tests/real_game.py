"""Plays the real game without a display, for tests that compare two runs or look at a picture.

    class ExampleTest(RealGame):
        def test_it(self):
            stock = self.play(900, hole='normal:1:1', memory=899)
            mine = self.play(900, hole='normal:1:1', memory=899, settings={'hud_style': 'modern'})
            self.assert_same_game(stock, mine)

Several runs at once: self.play_all([dict(...), dict(...)]). See tests/native.py for what these
tests need (KDC_USA_ROM, KDC_HOST_BUILD). Nothing here writes into the repository.
"""
from concurrent.futures import ThreadPoolExecutor
import os
from pathlib import Path
import shlex
import shutil
import subprocess
import tempfile

from tests.native import NativeTest
from tools.input_recording import host_script

SEATS = ('SourceP1 = 0', 'SourceP2 = 0')


# Presses Escape on the X display as a keyboard would, until the log says that the panel has closed.
ESCAPE = '''
import ctypes, pathlib, sys, time
x11, test = ctypes.CDLL('libX11.so.6'), ctypes.CDLL('libXtst.so.6')
x11.XOpenDisplay.restype = ctypes.c_void_p
display = ctypes.c_void_p(x11.XOpenDisplay(None))
code = x11.XKeysymToKeycode(display, ctypes.c_ulong(0xff1b))
log = pathlib.Path(sys.argv[1])
for _ in range(240):
    text = log.read_text(errors='replace') if log.exists() else ''
    if 'CLOSED after' in text.split(' OPEN - guest frozen until it closes (')[-1] and ' closes (' in text:
        break
    if ' OPEN - guest frozen until it closes (' in text:
        for down in (1, 0):
            test.XTestFakeKeyEvent(display, code, down, ctypes.c_ulong(0))
            x11.XFlush(display)
            time.sleep(0.1)
    time.sleep(0.25)
'''


def read_ppm(path):
    """(width, height, RGB bytes)"""
    data = Path(path).read_bytes()
    magic, size, _, pixels = data.split(b'\n', 3)
    assert magic == b'P6'
    width, height = map(int, size.split())
    return width, height, pixels


class Played:
    def __init__(self, folder, log):
        self.folder, self.log = Path(folder), log

    def memory(self, frame=None):
        dumps = sorted((self.folder / 'frames').glob('*wram.bin'))
        if frame is not None:
            dumps = [p for p in dumps if f'{frame}' in p.name]
        return dumps[-1].read_bytes()

    @property
    def save(self):
        return (self.folder / 'saves/save.srm').read_bytes()

    def shot(self, name):
        return read_ppm(self.folder / 'shots' / name)


class RealGame(NativeTest):
    def setUp(self):
        self.rom = self.usa_rom()
        self.build_dir = self.host_build()
        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        self.home = Path(folder.name)
        self.runs = 0

    def play(self, frames, *, hole=None, press=(), screen=(), settings=None, memory=None, gl=False,
             size='1280x720', wide=False, env=None, shots=None, arguments=(), files=None, number=None, script='',
             renderer=None, follow=None,
             escape=False):
        """`press`: (frame, button[, frames]). `script`: lines of the host's own script before these. `screen`: lines of KDC_SCREEN_SCRIPT. `memory`: the
        frame, or a (first, last), whose work RAM is kept. `shots`: likewise for pictures. `renderer`: in place
        of the one that `gl` names. `follow`: with `gl`, wait for this line of the log, which may be that of a
        game started in place of this one. `escape`: with `follow`, press that key once one of the host's own
        panels is open."""
        if number is None:
            number = self.runs
            self.runs += 1
        folder = self.home / f'run{number}'
        for name in ('saves', 'shots', 'frames'):
            (folder / name).mkdir(parents=True)
        (folder / 'saves/save.srm').write_bytes(bytes(8192))
        if (self.build_dir / 'assets').is_dir():
            (folder / 'assets').symlink_to(self.build_dir / 'assets')
        for name, content in (files or {}).items():
            (folder / name).parent.mkdir(parents=True, exist_ok=True)
            (folder / name).write_bytes(content)
        if settings:
            lines = ''.join(f'{k} = {v}\n' for k, v in settings.items())
            (folder / 'kdc-settings.ini').write_text('version = 1\n' + lines)
        (folder / 'config.ini').write_text(
            '[General]\nAutosave = 0\nDisableFrameDelay = 1\n'
            f'[Graphics]\nWindowSize = {size}\nOutputMethod = {"OpenGL" if gl and not renderer else "SDL-Software"}\n'
            + (f'Renderer = {renderer}\n' if renderer else '') +
            f'NewRenderer = 1\nVSync = 0\nWidescreen = {int(wide)}\n'
            '[Sound]\nEnableAudio = 1\nAudioFreq = 32000\nAudioChannels = 2\nAudioSamples = 512\n'
            '[Controller]\n' + '\n'.join(SEATS) + '\n'
            '[GamepadMap]\nEnableGamepad1 = false\nEnableGamepad2 = false\n')
        around = {k: v for k, v in os.environ.items() if not k.startswith(('SNESRECOMP_', 'KDC_'))}
        around.update(SDL_AUDIODRIVER='dummy', SNESRECOMP_RUN_FRAMES=str(frames),
                      SNESRECOMP_PRESENTED_DIR=str(folder / 'shots'))
        first, last = shots if isinstance(shots, tuple) else (shots, shots)
        around['SNESRECOMP_SCREENSHOT_FROM'] = str(99999999 if first is None else first)
        if first is not None:
            around['SNESRECOMP_SCREENSHOT_TO'] = str(last)
        # Courses and results are kept beside the program, so each run has its own.
        name = 'KirbyDreamCourseRecomp' + ('.exe' if os.name == 'nt' else '')
        try:
            os.link(self.build_dir / name, folder / name)
        except OSError:
            shutil.copy2(self.build_dir / name, folder / name)
        command = [str(folder / name),
                   '--no-launcher', '--config', str(folder / 'config.ini'), '--rom', str(self.rom)]
        if gl:
            around['SNESRECOMP_OPENGL_SOFTWARE'] = '1'
            if follow:
                wait = ('log=$1; line=$2; shift 2; "$@" >"$log" 2>&1 </dev/null; code=$?; n=0; '
                        'until grep -qF "$line" "$log" || [ $n -ge 60 ]; do sleep 1; n=$((n+1)); done; '
                        'sleep 2; cat "$log"; exit $code')
                if escape:
                    (folder / 'escape.py').write_text(ESCAPE)
                    wait = f'python3 {shlex.quote(str(folder / "escape.py"))} "$1" & ' + wait
                command = ['sh', '-c', wait, 'sh', str(folder / 'log.txt'), follow, *command]
            command = ['xvfb-run', '-a', '-s', '-screen 0 3840x2160x24', *command]
        else:
            around['SDL_VIDEODRIVER'] = 'dummy'
        if hole:
            command += ['--dev-hole', hole]
        if press or script:
            events = [dict(frame=p[0], button=p[1], count=p[2] if len(p) > 2 else 2) for p in press]
            (folder / 'input.txt').write_text(script + (host_script(dict(events=events)) if events else ''))
            command += ['--script', str(folder / 'input.txt')]
        if screen:
            (folder / 'screen.txt').write_text('\n'.join(screen) + '\n')
            around['KDC_SCREEN_SCRIPT'] = str(folder / 'screen.txt')
        if memory is not None:
            first, last = memory if isinstance(memory, tuple) else (memory, memory)
            around.update(SNESRECOMP_FRAMEDUMP_START=str(first), SNESRECOMP_FRAMEDUMP_END=str(last))
            command += ['--framedump', str(folder / 'frames')]
        around.update(env or {})
        result = subprocess.run([*command, *map(str, arguments)], cwd=folder, env=around,
                                capture_output=True, text=True, errors='replace', timeout=280)
        log = result.stdout + result.stderr
        self.assertEqual(result.returncode, 0, log[-4000:])
        return Played(folder, log)

    def play_all(self, runs, jobs=3):
        numbered = [dict(run, number=self.runs + i) for i, run in enumerate(runs)]
        self.runs += len(runs)
        with ThreadPoolExecutor(jobs) as pool:
            return list(pool.map(lambda run: self.play(run.pop('frames'), **run), numbered))

    def assert_same_game(self, one, other):
        """The whole of work RAM and the save, byte for byte."""
        self.assert_same_bytes(one.memory(), other.memory(), 'work RAM')
        self.assert_same_bytes(one.save, other.save, 'save')

    def assert_same_bytes(self, one, other, what):
        self.assertEqual(len(one), len(other))
        if one != other:
            where = [f'{i:05x}' for i, (a, b) in enumerate(zip(one, other)) if a != b]
            self.fail(f'{what} differs in {len(where)} bytes: {" ".join(where[:16])}')
