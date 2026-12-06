#!/usr/bin/env python3
"""Local development checks. Requires existing NCS v3.4.0 and mobile dependencies."""
import argparse
import json
import os
from pathlib import Path
import platform
import shlex
import shutil
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[2]
OUT = ROOT / 'build-checks'
ENV = os.environ.copy()
def local_config(key):
    result = subprocess.run(['git', 'config', '--local', '--get', key], cwd=ROOT,
                            text=True, capture_output=True)
    return result.stdout.strip() if result.returncode == 0 else None


NCS = Path(ENV.get('NCS_ROOT') or local_config('dryspool.ncsRoot') or
           '/opt/nordic/ncs/v3.4.0').resolve()


def environment():
    # Load the optional Nordic desktop toolchain environment.
    toolchain = ENV.get('NCS_TOOLCHAIN_ROOT') or local_config('dryspool.toolchainRoot')
    if toolchain:
        base = Path(toolchain).resolve()
        for entry in json.loads((base / 'environment.json').read_text())['env_vars']:
            key = entry['key']
            value = entry.get('value')
            if entry['type'] == 'relative_paths':
                value = os.pathsep.join(str(base / p) for p in entry['values'])
                if entry.get('existing_value_treatment') == 'prepend_to' and ENV.get(key):
                    value += os.pathsep + ENV[key]
            ENV[key] = value
    ENV['ZEPHYR_BASE'] = str(NCS / 'zephyr')
    ENV['PYTHONUNBUFFERED'] = '1'
    ENV['CCACHE_DIR'] = str(OUT / 'ccache')
    ENV['XDG_CACHE_HOME'] = str(OUT / 'cache')
    if platform.system() == 'Darwin' and 'SDKROOT' not in ENV:
        # Apple clang on this workstation requires the matching installed SDK.
        sdk = Path('/Library/Developer/CommandLineTools/SDKs/MacOSX15.4.sdk')
        if sdk.exists():
            ENV['SDKROOT'] = str(sdk)


def tool(name):
    found = shutil.which(name, path=ENV.get('PATH'))
    if not found and name == 'node':
        found = local_config('dryspool.node')
        if found and not Path(found).is_file():
            found = None
    if not found:
        raise RuntimeError(f'Missing {name}. See docs/DEVELOPMENT_CHECKS.md; no check was skipped.')
    return found


def run(args, log, cwd=ROOT, timeout=900):
    args = [str(a) for a in args]
    print('+ ' + shlex.join(args), flush=True)
    with (OUT / (log + '.log')).open('a') as f:
        f.write('+ ' + shlex.join(args) + '\n'); f.flush()
        try:
            result = subprocess.run(args, cwd=cwd, env=ENV, stdout=f,
                                    stderr=subprocess.STDOUT, timeout=timeout)
        except subprocess.TimeoutExpired:
            raise RuntimeError(f'Timed out; see build-checks/{log}.log') from None
    if result.returncode:
        print((OUT / (log + '.log')).read_text(errors='replace')[-10000:])
        raise RuntimeError(f'Failed ({result.returncode}); see build-checks/{log}.log')


def host(analyze=False):
    cjson = NCS / 'modules/lib/cjson'
    if not (cjson / 'cJSON.c').exists():
        raise RuntimeError(f'Missing NCS cJSON at {cjson}')
    # Each entry reuses an existing executable test; production sources are linked
    # separately unless the test itself includes the implementation under test.
    cases = {
        'fan': ([], [], []),
        'calibration': (['spool/calibration.c'], [], []),
        'calibration_two_point': (['spool/calibration.c'], [], []),
        'commands': (['spool/calibration.c'], [], []),
        'profile': (['spool/calibration.c'], [], []),
        'telemetry': ([], [], []),
        'weight_baseline': (['nfc/weight_baseline.c'], [], []),
        'baseline_reset_store': (['nfc/weight_baseline.c', 'nfc/weight_baseline_store.c'], [], []),
        'nau7802': ([], [], []),
        'environment': (['sensors/bme280.c'], ['environment_fakes'], []),
        'readings_events': ([], [], ['CONFIG_DRYSPOOL_CLOUD=1']),
        'shadow_events': ([str(cjson / 'cJSON.c')], ['cloud_fakes'],
                          ['CONFIG_DRYSPOOL_NFC=1', 'CONFIG_DRYSPOOL_NFC_WEIGHT_TRIGGER=1', 'CONFIG_SAMPLE_MEMFAULT_FOTA=1']),
        'web_fota': ([], ['fota_fakes', 'cloud_fakes'], ['CONFIG_SAMPLE_MEMFAULT_FOTA=1']),
        'mqtt_worker': ([str(cjson / 'cJSON.c')], ['mqtt_fakes'], []),
    }
    compiler = tool('clang')
    for name, (sources, fakes, defines) in cases.items():
        flags = ['-std=c11', '-g', '-I', str(ROOT / 'firmware/src'), '-I', str(cjson)]
        for fake in fakes + ['fakes']:
            flags += ['-I', str(ROOT / 'firmware/tests' / fake)]
        flags += ['-D' + d for d in defines]
        if ENV.get('SDKROOT') and platform.system() == 'Darwin':
            flags += ['-isysroot', ENV['SDKROOT']]
        files = [ROOT / f'firmware/tests/{name}_test.c']
        files += [Path(src) if Path(src).is_absolute() else ROOT / 'firmware/src' / src for src in sources]
        if analyze:
            for i, source in enumerate(files):
                if source == cjson / 'cJSON.c':
                    continue
                run([compiler, '--analyze', '-Xanalyzer', '-analyzer-werror', *flags,
                     source, '-o', OUT / f'{name}-{i}.plist'], 'static-analysis')
        else:
            exe = OUT / ('host-' + name)
            run([compiler, *flags, '-fsanitize=address,undefined', *files, '-o', exe], 'host-tests')
            run([exe], 'host-tests', timeout=60)
    print(f'{len(cases)} host test targets: ' + ('analyzed' if analyze else 'passed'))


def changed_files(base):
    args = ['git', 'diff', '--name-only', '-z', '--diff-filter=ACMR']
    args += [base, 'HEAD'] if base else ['--cached']
    data = subprocess.check_output(args, cwd=ROOT)
    return [p for p in data.decode().split('\0') if p and p.startswith(('firmware/src/', 'firmware/tests/')) and Path(p).suffix in ('.c', '.h', '.cpp', '.hpp')]


def formatting(base):
    files = changed_files(base)
    if files:
        run([tool('clang-format'), '--dry-run', '--Werror', *files], 'format')
    else:
        (OUT / 'format.log').write_text('No changed project C/C++ files to format-check.\n')
    print(f'Format check: {len(files)} changed C/C++ files')


def ztest():
    run([tool('python3'), NCS / 'zephyr/scripts/twister', '-T', ROOT / 'firmware/tests',
         '-p', 'qemu_cortex_m3', '--inline-logs', '--clobber-output',
         '--outdir', OUT / 'twister', '--jobs', '2'], 'ztest', timeout=1200)
    report = json.loads((OUT / 'twister/twister.json').read_text())
    suites = report.get('testsuites', [])
    for expected in ['dryspool.nfc', 'dryspool.nfc_provision']:
        matches = [s for s in suites if s.get('name') == expected]
        if not matches or any(s.get('status') != 'passed' for s in matches):
            raise RuntimeError(f'{expected} did not run and pass; inspect twister.json')
    print('Both existing Ztest suites ran and passed in QEMU')


def mobile():
    if not (ROOT / 'mobile/node_modules').exists():
        raise RuntimeError('Run pnpm install --frozen-lockfile in mobile first.')
    run([tool('node'), '--test'], 'mobile-tests', ROOT / 'mobile', timeout=300)


def build():
    key = OUT / 'local-test-signing.pem'
    try:
        run([tool('python3'), NCS / 'bootloader/mcuboot/scripts/imgtool.py',
             'keygen', '-t', 'ecdsa-p256', '-k', key], 'firmware-build')
        run([tool('west'), 'build', '--sysbuild', '-p', 'always',
             '-b', 'nrf7002dk/nrf5340/cpuapp/ns', '-d', OUT / 'firmware', ROOT / 'firmware', '--',
             '-DDRYSPOOL_TRANSPORT=mqtt',
             '-DEXTRA_CONF_FILE=config/nfc.conf;config/nfc-scale.conf;' + str(ROOT / 'scripts/checks/firmware.conf'),
             '-DEXTRA_DTC_OVERLAY_FILE=config/nfc.overlay',
             '-DSB_CONFIG_BOOT_SIGNATURE_KEY_FILE=' + json.dumps(str(key))], 'firmware-build', timeout=1800)
        # Test artifacts are build evidence, never a release for provisioned devices.
        artifacts = OUT / 'artifacts'; artifacts.mkdir(exist_ok=True)
        for src in (OUT / 'firmware').rglob('*.hex'):
            dst = artifacts / src.relative_to(OUT / 'firmware')
            dst.parent.mkdir(parents=True, exist_ok=True); shutil.copyfile(src, dst)
        if not list(artifacts.rglob('*.hex')):
            raise RuntimeError('Firmware build produced no HEX artifacts')
    finally:
        key.unlink(missing_ok=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('check', choices=['all', 'host', 'analyze', 'format', 'ztest', 'mobile', 'build'])
    parser.add_argument('--base', help='Compare changed C/C++ files against this commit; default: staged files')
    args = parser.parse_args()
    OUT.mkdir(exist_ok=True); environment()
    checks = {'format': lambda: formatting(args.base), 'host': host,
              'analyze': lambda: host(True), 'mobile': mobile, 'ztest': ztest, 'build': build}
    names = ['format', 'host', 'analyze', 'mobile', 'ztest'] if args.check == 'all' else [args.check]
    for name in names:
        (OUT / {'host': 'host-tests', 'analyze': 'static-analysis', 'mobile': 'mobile-tests',
                'build': 'firmware-build'}.get(name, name)).with_suffix('.log').unlink(missing_ok=True)
        checks[name]()
    print('Requested checks passed.')


if __name__ == '__main__':
    try:
        main()
    except (RuntimeError, subprocess.CalledProcessError, OSError) as exc:
        sys.exit(str(exc))
