"""Makes soundtrack packs of plain tones, so that no audio file is kept in the repository."""
import json
import math
import shutil
import struct
import subprocess
from pathlib import Path


def tone(frequency, frames, rate, amplitude=0.3):
    """Interleaved stereo samples: the right side is the left one at half the level."""
    out = []
    for i in range(frames):
        value = amplitude * 32767 * math.sin(2 * math.pi * frequency * i / rate)
        out += [round(value), round(value / 2)]
    return out


def write_wav(path, samples, rate):
    data = struct.pack(f'<{len(samples)}h', *samples)
    Path(path).write_bytes(b'RIFF' + struct.pack('<I', 36 + len(data)) + b'WAVEfmt ' +
                           struct.pack('<IHHIIHH', 16, 1, 2, rate, rate * 4, 4, 16) +
                           b'data' + struct.pack('<I', len(data)) + data)


def _crc(data, polynomial, bits):
    top, mask, value = 1 << (bits - 1), (1 << bits) - 1, 0
    for byte in data:
        value ^= byte << (bits - 8)
        for _ in range(8):
            value = ((value << 1) ^ polynomial if value & top else value << 1) & mask
    return value


def write_flac(path, samples, rate, comments=()):
    """FLAC with uncompressed blocks: every decoder must take it."""
    frames, block = len(samples) // 2, 4096
    info = struct.pack('>HH', block, block) + bytes(6)
    info += ((rate << 44) | (1 << 41) | (15 << 36) | frames).to_bytes(8, 'big') + bytes(16)
    text = b''.join(struct.pack('<I', len(c)) + c for c in (c.encode() for c in comments))
    note = struct.pack('<I', 4) + b'test' + struct.pack('<I', len(comments)) + text
    out = b'fLaC' + bytes([0]) + len(info).to_bytes(3, 'big') + info
    out += bytes([0x84]) + len(note).to_bytes(3, 'big') + note
    for number, start in enumerate(range(0, frames, block)):
        size = min(block, frames - start)
        # Fixed blocks, a 16-bit size, the rate of the header, left and right, 16 bits.
        header = bytes([0xff, 0xf8, 0x70, 0x18]) + chr(number).encode('utf-8') + struct.pack('>H', size - 1)
        header += bytes([_crc(header, 0x07, 8)])
        body = b''
        for side in range(2):
            part = samples[start * 2 + side:(start + size) * 2:2]
            body += bytes([0x02]) + struct.pack(f'>{size}h', *part)
        out += header + body + struct.pack('>H', _crc(header + body, 0x8005, 16))
    Path(path).write_bytes(out)


def write_ogg(path, samples, rate):
    """False without a Vorbis encoder on this computer."""
    wav = Path(path).with_suffix('.source.wav')
    write_wav(wav, samples, rate)
    try:
        for command in (['oggenc', '-Q', '-q', '6', '-o', str(path), str(wav)],
                        ['ffmpeg', '-v', 'error', '-y', '-i', str(wav), '-c:a', 'libvorbis', '-q:a', '6', str(path)]):
            if shutil.which(command[0]) and subprocess.run(command, capture_output=True).returncode == 0:
                return True
        return False
    finally:
        wav.unlink()


def write_pack(folder, songs, name='Test tones'):
    folder = Path(folder)
    folder.mkdir(parents=True, exist_ok=True)
    (folder / 'pack.json').write_text(json.dumps({'format': 1, 'name': name, 'songs': songs}))
    return folder
