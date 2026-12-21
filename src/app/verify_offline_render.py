#!/usr/bin/env python3
"""Check the native file adapter: format, channels, lengths and real controls.

Kernel qualifications are recorded separately. These checks exercise OWN
file boundaries/routing, not Source parity, without opening a device or UI.
"""
from pathlib import Path
import argparse
import hashlib
import json
import math
import platform
import struct
import subprocess
import uuid
import wave

parser = argparse.ArgumentParser()
parser.add_argument('renderer', type=Path)
parser.add_argument('evidence', type=Path)
parser.add_argument('preset', type=Path)
args = parser.parse_args()
OUT = args.evidence.resolve() / ('run-' + uuid.uuid4().hex[:12])
OUT.mkdir(parents=True)
commands = []
windows_pcm_cases = {}
on_windows = platform.system() == 'Windows'


def fixture(name, frames, channels, rate, equal=False):
    path = OUT / (name + '.wav')
    values = []
    for i in range(frames):
        envelope = math.exp(-i / (rate * 0.14))
        left = int(3000 * envelope * math.sin(2 * math.pi * 220 * i / rate))
        right = left if equal else int(1900 * envelope * math.sin(2 * math.pi * 331 * i / rate))
        values.extend([left] if channels == 1 else [left, right])
    with wave.open(str(path), 'wb') as writer:
        writer.setparams((channels, 2, rate, frames, 'NONE', 'not compressed'))
        writer.writeframes(struct.pack('<' + str(len(values)) + 'h', *values))
    return path


def read_float_wav(path):
    raw = path.read_bytes()
    if raw[:4] != b'RIFF' or raw[8:12] != b'WAVE': raise AssertionError('Invalid output WAV')
    chunks, position = {}, 12
    while position + 8 <= len(raw):
        name, length = struct.unpack_from('<4sI', raw, position)
        chunk = raw[position + 8:position + 8 + length]
        if len(chunk) != length: raise AssertionError('Truncated WAV chunk')
        chunks[name] = chunk
        position += 8 + length + (length % 2)
    tag, channels, rate, _, _, depth = struct.unpack_from('<HHIIHH', chunks[b'fmt '])
    if tag == 0xfffe: tag = struct.unpack_from('<I', chunks[b'fmt '], 24)[0]
    if tag != 3 or depth != 32: raise AssertionError('Output is not IEEE float32')
    data = chunks[b'data']
    samples = struct.unpack('<' + str(len(data) // 4) + 'f', data)
    if not all(map(math.isfinite, samples)): raise AssertionError('Non-finite rendered audio')
    return dict(channels=channels, rate=rate, frames=len(data) // (channels * 4),
                peak=max(map(abs, samples)), data_sha256=hashlib.sha256(data).hexdigest()), data


def render_once(name, module, source, extra):
    output = OUT / (name + '.wav')
    command = [str(args.renderer.resolve()), '--input', str(source), '--output', str(output), '--module', module, *extra]
    commands.append(command)
    run = subprocess.run(command, capture_output=True, text=True)
    (OUT / (name + '.stderr')).write_text(run.stderr)
    if run.returncode: raise AssertionError(f'Render failed: {module}: {run.stderr}')
    native_report = json.loads(run.stdout)
    (OUT / (name + '.json')).write_text(json.dumps(native_report, indent=2) + '\n')
    parsed, audio = read_float_wav(output)
    for key in ['channels', 'frames']:
        if native_report[key] != parsed[key]: raise AssertionError('WAV/report mismatch')
    if parsed['rate'] != native_report.get('sample_rate_file', native_report['sample_rate_inner_core']): raise AssertionError('Sample rate changed')
    if abs(parsed['peak'] - native_report['output_peak']) > 1e-6: raise AssertionError('Peak mismatch')
    if not parsed['peak'] > 1e-8: raise AssertionError('Unexpected silence')
    with wave.open(str(source), 'rb') as reader:
        if (native_report['input_channels'], native_report['input_frames']) != (reader.getnchannels(), reader.getnframes()):
            raise AssertionError('Input WAV routing or frame count changed')
    if native_report['block_frames'] != 32:
        raise AssertionError('Offline renderer block size changed')
    parsed.update({key: native_report[key] for key in ('input_channels', 'input_frames', 'block_frames')})
    return parsed, audio, command


def render(name, module, source, extra=()):
    parsed, audio, command = render_once(name, module, source, extra)
    if on_windows and not name.endswith('-repeat'):
        second, repeated, _ = render_once(name + '-windows-replay', module, source, extra)
        if parsed != second or audio != repeated:
            raise AssertionError(f'Windows PCM replay differs for {name}')
        windows_pcm_cases[name] = dict(
            module=module, input_sha256=hashlib.sha256(source.read_bytes()).hexdigest(),
            sample_rate=parsed['rate'], input_channels=parsed['input_channels'],
            output_channels=parsed['channels'], block_frames=parsed['block_frames'],
            input_frames=parsed['input_frames'], frames=parsed['frames'],
            compared_words=len(audio) // 4, different_words=0, output_sha256=parsed['data_sha256'],
            windows_reference_comparison='no_verified_matching_capture',
        )
    return parsed, audio, command


mono = fixture('input-mono-48k', 2003, 1, 48000)
stereo = fixture('input-stereo-44100', 2065, 2, 44100)
equal = fixture('input-equal-stereo-96k', 2017, 2, 96000, equal=True)
early_input = fixture('input-early-48k', 48001, 2, 48000)
reports = {}
for module in ['d30', 'star', '1981', '1981-d30', '1981-star', 'protein', 'protein-d30', 'protein-star', 'compressor-neural', 'tape-wow']:
    parsed, _, _ = render(module, module, mono)
    if parsed['frames'] != 2003 or parsed['channels'] != 1 or parsed['rate'] != 48000:
        raise AssertionError('Lost partial block, channel or rate')
    reports[module] = parsed
stereo_report, stereo_audio, _ = render('stereo-routing', '1981-d30', stereo)
if stereo_report['frames'] != 2065 or stereo_report['channels'] != 2:
    raise AssertionError('Stereo frame/channel mismatch')
if all(stereo_audio[i:i + 4] == stereo_audio[i + 4:i + 8] for i in range(0, len(stereo_audio), 8)):
    raise AssertionError('Asymmetric stereo was collapsed')
equal_report, equal_audio, _ = render('equal-channel-states', 'd30', equal)
if equal_report['frames'] != 2017 or equal_report['channels'] != 2:
    raise AssertionError('96k frame/channel mismatch')
if any(equal_audio[i:i + 4] != equal_audio[i + 4:i + 8] for i in range(0, len(equal_audio), 8)):
    raise AssertionError('Independent equal states diverged')
reports['stereo'] = stereo_report
reports['equal_96k'] = equal_report
low, low_data, _ = render('d30-control-low', 'd30', mono, ['--amp-volume', '.1', '--amp-master', '.1'])
high, high_data, _ = render('d30-control-high', 'd30', mono, ['--amp-volume', '.9', '--amp-master', '.9'])
if low_data == high_data: raise AssertionError('D30 controls did not reach model')
star_low, star_low_data, _ = render('star-mode0', 'star', mono, ['--amp-mode', '0'])
star_high, star_high_data, _ = render('star-mode2', 'star', mono, ['--amp-mode', '2'])
if star_low_data == star_high_data: raise AssertionError('Star mode did not reach model')
first, first_data, repeat_command = render('1981-controls', '1981', mono, ['--drive', '.9', '--drive-cut', '.1'])
repeat, repeat_data, _ = render('1981-repeat', '1981', mono, ['--drive', '.9', '--drive-cut', '.1'])
if first_data != repeat_data: raise AssertionError('Non-deterministic offline output')
if first['data_sha256'] == reports['1981']['data_sha256']: raise AssertionError('Drive controls ignored')
protein_plain, protein_data, _ = render('protein-no-boost', 'protein', mono, ['--protein-midboost', '0'])
protein_boost, protein_boost_data, _ = render('protein-with-boost', 'protein', mono, ['--protein-midboost', '1'])
if protein_data == protein_boost_data: raise AssertionError('Protein MidBoost did not reach recovered filter')
reports['early'], _, _ = render('early', 'early', early_input, ['--predelay-ms', '17'])
if reports['early']['frames'] != 48001 or reports['early']['channels'] != 2:
    raise AssertionError('Early reflections length/channel mismatch')
preset = args.preset.resolve()
native_flags = ['--preset', str(preset), '--tail-ms', '250']
reports['native_preset'], native_data, _ = render('native-preset', 'preset', mono, native_flags)
_, native_repeat, _ = render('native-preset-repeat', 'preset', mono, native_flags)
if native_data != native_repeat: raise AssertionError('Native preset stream was nondeterministic')
if reports['native_preset']['frames'] != 14003 or reports['native_preset']['channels'] != 2:
    raise AssertionError('Native preset tail/partial frames changed')
reports['native_preset_44100'], _, _ = render('native-preset-44100', 'preset', stereo, ['--preset', str(preset)])
if reports['native_preset_44100']['frames'] != 2065 or reports['native_preset_44100']['rate'] != 44100:
    raise AssertionError('Native preset resampler lost host frame length/rate')
native_metadata = json.loads((OUT / 'native-preset.json').read_text())
renderer_architecture = 'non-mac'
if platform.system() == 'Darwin':
    architecture = subprocess.run(['/usr/bin/lipo', '-archs', str(args.renderer.resolve())],
                                  capture_output=True, text=True, check=True).stdout.split()
    if architecture not in (['arm64'], ['x86_64']):
        raise AssertionError('This renderer profile check requires a single reviewed architecture')
    renderer_architecture = architecture[0]
expected_amp_profile = ('own-prepared-three-mac-amps'
                        if renderer_architecture == 'arm64' else 'windows-pe')
if native_metadata.get('amp_kernel_profile') != expected_amp_profile:
    raise AssertionError('Native preset renderer has a missing or stale amp profile')
expected_amp_prepare = ('own-native-fresh-48k-three-mac-path0'
                        if renderer_architecture == 'arm64' else 'legacy-native-prepare')
if native_metadata.get('amp_preparation_policy') != expected_amp_prepare:
    raise AssertionError('Native preset renderer has a missing or stale amp preparation policy')
if native_metadata.get('amp_output_mapper_profile') != 'windows-pe-recovered':
    raise AssertionError('Native preset renderer overstates the amp Output mapper qualification')
if not native_metadata['original_resampling'] or not native_metadata['cabinet_included'] \
        or native_metadata['complete_preset_chain'] or native_metadata['sample_rate_inner_core'] != 48000:
    raise AssertionError('Native preset scope metadata is inaccurate')
destination = Path(repeat_command[repeat_command.index('--output') + 1])
before = hashlib.sha256(destination.read_bytes()).hexdigest()
result = subprocess.run(repeat_command, capture_output=True, text=True)
commands.append(repeat_command)
if result.returncode != 1 or before != hashlib.sha256(destination.read_bytes()).hexdigest():
    raise AssertionError('Existing output was not rejected cleanly and preserved')
for flag, value in [('--amp-volume', 'nan'), ('--drive', '2'), ('--unknown', '1')]:
    bad_output = OUT / ('must-not-exist-' + flag[2:] + '.wav')
    command = [str(args.renderer.resolve()), '--input', str(mono), '--output', str(bad_output),
               '--module', 'd30', flag, value]
    commands.append(command)
    result = subprocess.run(command, capture_output=True, text=True)
    if result.returncode != 1 or bad_output.exists(): raise AssertionError('Invalid option was not rejected cleanly')
report = dict(passed=True, renderer=str(args.renderer.resolve()), evidence=str(OUT), modules=reports,
              renderer_architecture=renderer_architecture, amp_kernel_profile=expected_amp_profile,
              amp_preparation_policy=expected_amp_prepare,
              checks=['IEEE float32 output with finite samples and reported peaks',
                      'Exact mono/stereo lengths including partial final 32-frame blocks',
                      '44.1/48/96k file-rate preservation', 'Independent equal/asymmetric channel states',
                      'D30 and 1981 controls alter audio; repeated renders are deterministic',
                      'Existing output preserved; invalid/non-finite controls rejected before output creation'],
              limits=['Own offline routing at file rate; original oversampling/host/preset chain not qualified.',
                      'Kernel qualifications are separate; this adapter check does not establish Source parity.'])
if on_windows:
    report['windows_pcm_cases'] = windows_pcm_cases
(OUT / 'commands.json').write_text(json.dumps(commands, indent=2) + '\n')
(args.evidence.resolve() / 'offline-tests.json').write_text(json.dumps(report, indent=2) + '\n')
print(json.dumps(report, indent=2))
