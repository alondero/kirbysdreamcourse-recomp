import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
TOOLS = ROOT / 'tools'


def powershell_executable():
    for name in ('pwsh', 'powershell'):
        found = shutil.which(name)
        if found:
            return found
    return None


SHELL = powershell_executable()


@unittest.skipUnless(SHELL, 'PowerShell is not available on this machine.')
class DeveloperSettingsTest(unittest.TestCase):
    def test_first_launch_seeds_mods_and_preserves_developer_choices(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            tools = root / 'tools'
            source = root / 'build'
            tools.mkdir()
            source.mkdir()
            shutil.copy2(TOOLS / 'play.ps1', tools)
            shutil.copy2(TOOLS / 'play_experimental.ps1', tools)
            # Exercise the real staging script without a ROM or a native host.
            (tools / 'invoke_native.ps1').write_text(
                'function Invoke-NativeCommand { param($FilePath, $ArgumentList)\n'
                '  return [pscustomobject]@{ ExitCode = 0 }\n}\n')
            (source / 'game.exe').write_bytes(b'host stub')
            (root / 'game.sfc').write_bytes(b'ROM stub')
            settings = {
                'config.ini': '[Graphics]\nWidescreen=1\n',
                'keybinds.ini': 'test bindings\n',
                'kdc-settings.ini': 'version = 1\nhd_textures = on\n',
                'kdc-hd.cfg': '1\n', 'kdc-presentation.cfg': '1 120\n',
                'kdc-hud.cfg': 'edges\n', 'kdc-widescreen.cfg': '21:9\n',
                'kdc-camera.cfg': '0\n',
                'kdc-transitions.cfg': '1\n',
            }
            for name, value in settings.items():
                (source / name).write_text(value)
            script = (
                "function Get-FileHash { param($LiteralPath, $Algorithm)\n"
                "  return [pscustomobject]@{ Hash = "
                "'0f984dc5fe8293f75e3b8fad98b0cb564706d9b1e3902b56415aa399c2d4df2b' }\n}\n"
                f"& '{tools / 'play.ps1'}' -Rom game.sfc "
                "-Executable build/game.exe -DevHole normal:1:1\n")
            result, _ = probe(script)
            self.assertEqual(result.returncode, 0, result.stderr)
            destination = root / 'local/dev-play'
            for name, value in settings.items():
                self.assertTrue((destination / name).is_file(), name)
                self.assertEqual((destination / name).read_text(), value)
                (destination / name).write_text('developer choice\n')
            wrapper_script = script.replace(str(tools / 'play.ps1'), str(tools / 'play_experimental.ps1'))
            result, _ = probe(wrapper_script)
            self.assertEqual(result.returncode, 0, result.stderr)
            for name, value in settings.items():
                self.assertEqual((destination / name).read_text(), 'developer choice\n')
                self.assertEqual((source / name).read_text(), value)


def probe(script):
    """Run a PowerShell snippet and return its stdout, stderr and markers."""
    with tempfile.TemporaryDirectory() as directory:
        path = Path(directory) / 'probe.ps1'
        path.write_text(script, encoding='utf-8-sig')
        result = subprocess.run(
            [SHELL, '-NoProfile', '-ExecutionPolicy', 'Bypass', '-File', str(path)],
            capture_output=True, text=True)
    values = {}
    for line in result.stdout.splitlines():
        if '=' in line:
            key, _, value = line.partition('=')
            values[key.strip()] = value.strip()
    return result, values


def noise_script(directory):
    """A script that writes to standard error, writes to standard output and
    exits with a chosen status."""
    path = Path(directory) / 'noise.py'
    path.write_text(
        'import sys\n'
        'sys.stderr.write("progress noise\\n")\n'
        'print("real output")\n'
        'sys.exit(3)\n', encoding='utf-8')
    return path


@unittest.skipUnless(SHELL, 'PowerShell is not available on this machine.')
class NativeCommandHelperTest(unittest.TestCase):
    """Windows PowerShell 5.1 turns native standard error into a terminating
    error as soon as the error stream is redirected, which used to abort
    tools/setup.ps1 on ordinary build progress output."""

    def test_native_stderr_does_not_abort_the_script(self):
        with tempfile.TemporaryDirectory() as directory:
            noise = noise_script(directory)
            script = (
                "$ErrorActionPreference = 'Stop'\n"
                ". '" + str(TOOLS / 'invoke_native.ps1') + "'\n"
                "$result = Invoke-NativeCommand -FilePath '" + sys.executable + "' -Quiet "
                "-ArgumentList @('" + str(noise) + "')\n"
                "Write-Host ('EXITCODE=' + $result.ExitCode)\n"
                "Write-Host ('STDOUT=' + ($result.Output -join '|'))\n"
                "Write-Host ('STDERR=' + ($result.Error -join '|'))\n"
                "Write-Host 'REACHED-END'\n")
            result, values = probe(script)
        self.assertIn('REACHED-END', result.stdout,
                      'the script aborted on native standard error: ' + result.stderr)
        self.assertEqual(values.get('EXITCODE'), '3')
        self.assertEqual(values.get('STDOUT'), 'real output')
        self.assertIn('progress noise', values.get('STDERR', ''))

    def test_result_can_be_assigned_without_output_pollution(self):
        with tempfile.TemporaryDirectory() as directory:
            noise = noise_script(directory)
            script = (
                "$ErrorActionPreference = 'Stop'\n"
                ". '" + str(TOOLS / 'invoke_native.ps1') + "'\n"
                "$result = Invoke-NativeCommand -FilePath '" + sys.executable + "' -Quiet "
                "-ArgumentList @('" + str(noise) + "')\n"
                "Write-Host ('OUTPUT=' + ($result.Output -join '|'))\n")
            result, values = probe(script)
        self.assertEqual(values.get('OUTPUT'), 'real output')

    def test_missing_command_is_reported(self):
        script = (
            "$ErrorActionPreference = 'Stop'\n"
            ". '" + str(TOOLS / 'invoke_native.ps1') + "'\n"
            "try { Invoke-NativeCommand -FilePath 'kdc-missing-command' -Quiet | Out-Null }\n"
            "catch { Write-Host 'REACHED-END' }\n")
        result, _ = probe(script)
        self.assertIn('REACHED-END', result.stdout)


@unittest.skipUnless(SHELL, 'PowerShell is not available on this machine.')
class NativeCMakeDiscoveryTest(unittest.TestCase):
    """A native Windows CMake is required: the MSYS build that ships with
    devkitPro can shadow the native one on PATH."""

    def test_a_native_cmake_is_discovered(self):
        script = (
            "$ErrorActionPreference = 'Stop'\n"
            ". '" + str(TOOLS / 'find_native_cmake.ps1') + "'\n"
            "try { $found = Find-NativeCMake }\n"
            "catch { Write-Host ('ERROR=' + $_.Exception.Message); exit 0 }\n"
            "Write-Host ('FOUND=' + $found)\n"
            "$generators = @(Get-NativeCMakeGenerators -Path $found)\n"
            "Write-Host ('MINGW=' + ('MinGW Makefiles' -in $generators))\n")
        result, values = probe(script)
        if 'ERROR' in values:
            self.skipTest('no native CMake is installed on this machine')
        self.assertTrue(values.get('FOUND', '').lower().endswith('cmake.exe'))
        self.assertEqual(values.get('MINGW'), 'True')

    def test_a_non_native_cmake_is_rejected(self):
        with tempfile.TemporaryDirectory() as directory:
            stub = Path(directory) / 'cmake.cmd'
            # A stub that reports only Unix Makefiles, like the MSYS build.
            stub.write_text('@echo off\r\necho {"generators": [{"name": "Unix Makefiles"}]}\r\n',
                            encoding='ascii')
            script = (
                "$ErrorActionPreference = 'Stop'\n"
                ". '" + str(TOOLS / 'find_native_cmake.ps1') + "'\n"
                "$stub = '" + str(stub) + "'\n"
                "Write-Host ('NATIVE=' + (Test-NativeCMake -Path $stub))\n"
                "try { Find-NativeCMake -CMake $stub | Out-Null; Write-Host 'REFUSED=False' }\n"
                "catch { Write-Host 'REFUSED=True' }\n")
            result, values = probe(script)
        self.assertEqual(values.get('NATIVE'), 'False')
        self.assertEqual(values.get('REFUSED'), 'True')

    def test_the_repository_tools_do_not_require_a_cmake_argument(self):
        for name in ('setup.ps1', 'prepare_guarded.ps1'):
            text = (TOOLS / name).read_text(encoding='utf-8-sig')
            self.assertNotIn('[Parameter(Mandatory=$true)][string]$CMake', text)
            self.assertIn('Find-NativeCMake', text)

    def test_python_setup_discovers_a_native_cmake(self):
        sys.path.insert(0, str(TOOLS))
        import setup as python_setup

        if sys.platform != 'win32':
            self.assertEqual(python_setup.find_native_cmake(), shutil.which('cmake'))
            return
        found = python_setup.find_native_cmake()
        self.assertTrue(found.lower().endswith('cmake.exe'))
        self.assertNotIn('msys2', found.lower())


@unittest.skipUnless(SHELL, 'PowerShell is not available on this machine.')
class AutomaticVariableTest(unittest.TestCase):
    """$Host is a read-only automatic variable. Assigning a native command's
    result to it aborted tools/headless.ps1 after the run, before run.json."""

    def test_tools_do_not_assign_read_only_automatic_variables(self):
        script = (
            "$ErrorActionPreference = 'Stop'\n"
            "$readOnly = @('host', 'true', 'false', 'null', 'pid', 'pshome', 'shellid')\n"
            "foreach ($file in Get-ChildItem -LiteralPath '" + str(TOOLS) + "' -Filter *.ps1) {\n"
            "  $tokens = $null; $errors = $null\n"
            "  $ast = [System.Management.Automation.Language.Parser]::ParseFile(\n"
            "    $file.FullName, [ref]$tokens, [ref]$errors)\n"
            "  $assignments = $ast.FindAll({ param($node)\n"
            "    $node -is [System.Management.Automation.Language.AssignmentStatementAst] -and\n"
            "    $node.Left -is [System.Management.Automation.Language.VariableExpressionAst] -and\n"
            "    $readOnly -contains $node.Left.VariablePath.UserPath.ToLowerInvariant() }, $true)\n"
            "  foreach ($node in $assignments) {\n"
            "    Write-Host ('ASSIGNS=' + $file.Name + ':' + $node.Extent.StartLineNumber) }\n"
            "}\n"
            "Write-Host 'DONE=1'\n")
        result, values = probe(script)
        self.assertEqual(values.get('DONE'), '1', result.stderr)
        assignments = [line for line in result.stdout.splitlines() if line.startswith('ASSIGNS=')]
        self.assertEqual(assignments, [])


if __name__ == '__main__':
    unittest.main()
