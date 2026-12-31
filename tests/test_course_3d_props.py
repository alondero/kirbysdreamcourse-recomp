import json
import os
from pathlib import Path
import struct
import tempfile

from tests.native import NativeTest

PACK = ['src/model_pack.c', 'src/pack_reader.c']


def cube(edit=None, animated=True, name=b'BIN\0'):
    """A binary glTF file of a cube from -1 to 1 that rises by 2 in one second. `edit` may
    change the description before it is written."""
    corners = [(x, y, z) for x in (-1, 1) for y in (-1, 1) for z in (-1, 1)]
    quads = [(0, 1, 3, 2), (4, 6, 7, 5), (0, 4, 5, 1), (2, 3, 7, 6), (0, 2, 6, 4), (1, 5, 7, 3)]
    indices = [i for a, b, c, d in quads for i in (a, b, c, a, c, d)]
    chunks = [b''.join(struct.pack('<3f', *c) for c in corners), struct.pack('<36H', *indices),
              struct.pack('<2f', 0, 1), struct.pack('<6f', 0, 0, 0, 0, 2, 0)]
    views, data = [], b''
    for chunk in chunks:
        views.append({'buffer': 0, 'byteOffset': len(data), 'byteLength': len(chunk)})
        data += chunk + bytes(-len(chunk) % 4)
    scene = {
        'asset': {'version': '2.0'}, 'scene': 0, 'scenes': [{'nodes': [0]}],
        'nodes': [{'children': [1], 'translation': [0, 1, 0]}, {'mesh': 0}],
        'meshes': [{'primitives': [{'attributes': {'POSITION': 0}, 'indices': 1, 'material': 0}]}],
        'materials': [{'pbrMetallicRoughness': {'baseColorFactor': [1, 0, 0, 1]}}],
        'accessors': [
            {'bufferView': 0, 'componentType': 5126, 'count': 8, 'type': 'VEC3'},
            {'bufferView': 1, 'componentType': 5123, 'count': 36, 'type': 'SCALAR'},
            {'bufferView': 2, 'componentType': 5126, 'count': 2, 'type': 'SCALAR'},
            {'bufferView': 3, 'componentType': 5126, 'count': 2, 'type': 'VEC3'}],
        'bufferViews': views, 'buffers': [{'byteLength': len(data)}]}
    if animated:
        scene['animations'] = [{'channels': [{'sampler': 0, 'target': {'node': 1, 'path': 'translation'}}],
                                'samplers': [{'input': 2, 'output': 3}]}]
    if edit:
        edit(scene)
    text = json.dumps(scene).encode()
    text += b' ' * (-len(text) % 4)
    body = struct.pack('<I4s', len(text), b'JSON') + text + struct.pack('<I4s', len(data), name) + data
    return struct.pack('<4sII', b'glTF', 2, 12 + len(body)) + body


class Course3dPropsTest(NativeTest):
    def test_rolling_squash_pictures_and_shapes(self):
        out = self.run_fixture('course_3d_props_test', 'src/course_3d_props.c', 'src/ball_forms.c', 'src/course_geometry.c')
        self.assertIn('props ok', out.stdout)

    def test_ball_and_shapes_on_the_gpu(self):
        for args in (('hw',), ('hw', '4'), ('es',)):
            if args[0] == 'es' and os.name == 'nt':
                continue
            with self.subTest(args):
                self.assertIn('solids ok', self.run_gl_fixture('kdc_diorama_gpu_fixture', *args))


class ModelPackTest(NativeTest):
    @classmethod
    def setUpClass(cls):
        directory = tempfile.TemporaryDirectory()
        cls.addClassCleanup(directory.cleanup)
        cls.folder = Path(directory.name)
        cls.reader = None

    def setUp(self):
        if not ModelPackTest.reader:
            flags = [] if os.name == 'nt' else ['-fsanitize=address,undefined', '-fno-sanitize-recover', '-g']
            ModelPackTest.reader = self.build(self.folder, 'model_pack_test', *PACK, framework=False, flags=flags)

    def ask(self, *arguments):
        return self.execute(self.reader, *arguments).stdout

    def parse(self, data, seconds=0):
        path = self.folder / 'one.glb'
        path.write_bytes(data)
        return self.ask('parse', path, seconds)

    def pack(self, name, models, **files):
        folder = self.folder / name
        folder.mkdir()
        for file, data in files.items():
            (folder / f'{file}.glb').write_bytes(data)
        (folder / 'manifest.json').write_text(json.dumps({'format': 1, 'name': 'Test', 'models': models}))
        return folder

    def test_a_cube_is_read_and_moves(self):
        out = self.parse(cube())
        self.assertIn('vertices 36 parts 1 nodes 2 tracks 1 seconds 1.00', out)
        self.assertIn('box -1.000 0.000 -1.000 to 1.000 2.000 1.000', out)
        self.assertIn('color ff0000', out)
        self.assertIn('box -1.000 1.000 -1.000 to 1.000 3.000 1.000', self.parse(cube(), 0.5))
        self.assertIn('box -1.000 1.000 -1.000 to 1.000 3.000 1.000', self.parse(cube(), 7.5))

    def test_what_is_not_sound_is_refused(self):
        def at(*path):
            def edit(scene):
                target = scene
                for step in path[:-2]:
                    target = target[step]
                target[path[-2]] = path[-1]
            return edit
        edits = {
            'too many vertices': at('accessors', 0, 'count', 9),
            'too many indices': at('accessors', 1, 'count', 3600000),
            'an offset past the end': at('bufferViews', 0, 'byteOffset', 100000),
            'a negative offset': at('bufferViews', 0, 'byteOffset', -4),
            'a length past the end': at('bufferViews', 3, 'byteLength', 16777216),
            'indices past the vertices': at('accessors', 0, 'count', 4),
            'a view that is not there': at('accessors', 0, 'bufferView', 99),
            'a position of bytes': at('accessors', 0, 'componentType', 5121),
            'a stride inside an element': at('bufferViews', 0, 'byteStride', 4),
            'a loop of nodes': at('nodes', 1, 'children', [0]),
            'a node that is its own child': at('nodes', 1, 'children', [1]),
            'a node that is not there': at('nodes', 0, 'children', [7]),
            'data elsewhere': at('buffers', 0, 'uri', '../../secret.bin'),
            'a required extension': at('extensionsRequired', ['KHR_draco_mesh_compression']),
            'a sparse accessor': at('accessors', 0, 'sparse', {'count': 1}),
            'lines': at('meshes', 0, 'primitives', 0, 'mode', 1),
            'an endless place': at('nodes', 0, 'translation', [1e30, 0, 0]),
            'a cubic animation': at('animations', 0, 'samplers', 0, 'interpolation', 'CUBICSPLINE'),
            'glTF 1': at('asset', 'version', '1.0'),
            'nothing to draw': at('scenes', 0, 'nodes', []),
        }
        for name, edit in edits.items():
            with self.subTest(name):
                self.assertTrue(self.parse(cube(edit)).startswith('refused: '))
        whole = cube()
        for name, data in {'nothing': b'', 'text': b'{}' * 40, 'half': whole[:len(whole) // 2],
                           'a false length': whole[:8] + struct.pack('<I', 1 << 30) + whole[12:],
                           'a false chunk': whole[:12] + b'\xff\xff\xff\xff' + whole[16:],
                           'no data': cube(name=b'NOPE'),
                           'not a number': whole[:-124 - 80] + b'\xff' * 204}.items():
            with self.subTest(name):
                self.assertTrue(self.parse(data).startswith('refused: '))

    def test_broken_copies_do_no_harm(self):
        path = self.folder / 'fuzz.glb'
        path.write_bytes(cube())
        out = self.ask('fuzz', path, 40000)
        self.assertIn('fuzzed 40000', out)
        self.assertNotIn(' 0 still sound', out)

    def test_manifest_binds_and_leaves_the_rest(self):
        folder = self.pack('good', {
            'foe:12': 'cube.glb', 'star': {'file': 'cube.glb', 'scale': 0.5, 'turn': 180},
            'ball:1': 'still.glb', 'task:73': 'broken.glb', 'foe:24': 'cube.glb', 'castle': 'cube.glb'},
            cube=cube(), still=cube(animated=False), broken=cube()[:300])
        for path in (folder, folder / 'manifest.json'):
            out = self.ask('load', path)
            self.assertIn('Test: 3 models, 3 left out', out)
            self.assertIn('foe 12: model 0, 36 vertices, scale 1.00', out)
            self.assertIn('star 0: model 0, 36 vertices, scale 0.50 turn 3.14', out)
            self.assertIn('ball 1: model 1', out)
            self.assertNotIn('task 73', out)
            self.assertNotIn('ball 0', out)

    def test_a_pack_cannot_name_files_elsewhere(self):
        (self.folder / 'outside.glb').write_bytes(cube())
        absolute = str(self.folder / 'outside.glb')
        names = ['../outside.glb', 'a/../../outside.glb', './outside.glb', absolute, '..\\outside.glb',
                 'C:\\outside.glb', 'C:outside.glb', '//host/outside.glb', 'a//b.glb', '.glb', 'outside.bin', '.../a.glb']
        for name in names:
            with self.subTest(name):
                self.assertEqual(self.ask('allowed', name).strip(), 'no')
        self.assertEqual(self.ask('allowed', 'foes/round one.glb').strip(), 'yes')
        folder = self.pack('bad', {f'foe:{i}': name for i, name in enumerate(names)})
        self.assertTrue(self.ask('load', folder).startswith('none: '))
        if os.name != 'nt':
            (folder / 'link.glb').symlink_to(self.folder / 'outside.glb')
            (folder / 'manifest.json').write_text(json.dumps({'format': 1, 'models': {'star': 'link.glb'}}))
            self.assertIn("not in the pack's folder", self.ask('load', folder))

    def test_a_bad_manifest_is_refused(self):
        folder = self.folder / 'manifests'
        folder.mkdir()
        self.assertTrue(self.ask('load', folder).startswith('none: '))
        for text in ('', '[]', '{', '{"format": 2, "models": {"star": "a.glb"}}', '{"format": 1}',
                     '{"format": 1, "models": []}', '[' * 5000, '{"format": 1, "models": {"star": 5}}'):
            with self.subTest(text[:40]):
                (folder / 'manifest.json').write_text(text)
                self.assertTrue(self.ask('load', folder).startswith('none: '))
