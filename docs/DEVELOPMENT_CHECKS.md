# Git Hooks and local development checks

We reuse the existing firmware and Dashboard tests through `scripts/checks/check.py`.

## Checks

- `host`: 14 existing host C test executables, with AddressSanitizer and UndefinedBehaviorSanitizer. These cover fan control, calibration, profiles, shell commands, telemetry mapping, baseline persistence, scale and environment handling, cloud events, MQTT recovery and OTA request handling.
- `analyze`: Clang static analysis of the same host test translation units and their linked project sources. It does not analyze all embedded-only code or third-party cJSON.
- `ztest`: both existing NFC Ztest suites on `qemu_cortex_m3`, using Nordic SDK v3.4.0. The runner requires both suites to execute and pass, rather than accepting a build-only result.
- `mobile`: the existing Node test suite in `mobile/test/`, using installed dependencies.
- `format`: clang-format checks changed project C/C++ files under `firmware/src/` and `firmware/tests/` against `.clang-format`. It checks staged files by default; `--base` optionally compares a specified commit with HEAD. Existing untouched files are not reformatted.
- `build`: a sysbuild of the nRF7002 DK MQTT + NFC + NFC scale-trigger configuration, including MCUboot. It generates and deletes a temporary ECDSA-P256 signing key and uses an all-zero, nonfunctional Memfault project-key placeholder from `scripts/checks/firmware.conf` to satisfy the SDK compile-time check. HEX files are build evidence, not releases for devices provisioned with the team's signing key.

`all` runs format, host, analyze, mobile and ztest. Firmware build is a separate local command: `python3 scripts/checks/check.py build`. Logs and generated files go under ignored `build-checks/`.

## Local setup

Install NCS v3.4.0 with its matching toolchain, Clang/clang-format, Python 3, Node 24, and the pnpm version specified by `mobile/package.json`. Install Dashboard dependencies with `pnpm install --frozen-lockfile` from `mobile/`.

For the Nordic desktop installation on this Mac, run from the repository root:

```sh
python3 scripts/checks/install-hooks.py \
  --ncs-root /opt/nordic/ncs/v3.4.0 \
  --toolchain-root /opt/nordic/ncs/toolchains/ccc010f809
python3 scripts/checks/check.py all
```

Use your own SDK/toolchain paths on another computer. The installer saves paths in this clone's Git configuration and sets `core.hooksPath=.githooks`; every new clone needs setup. It refuses to replace another configured hooks directory. With an already activated Nordic shell, omit `--toolchain-root`. `NCS_ROOT` and `NCS_TOOLCHAIN_ROOT` environment variables override the saved paths.

The pre-commit hook checks staged whitespace and runs `all`. Stage or stash implementation/check-file edits and stage new implementation/check files before committing so the tested working tree matches the code being committed. Missing tools or failing checks stop the commit. It does not build firmware, contact devices or flash hardware. To format a changed C file, use `clang-format -i path/to/file.c`, then stage it again. Avoid committing partially staged implementation files.

## Local verification (2026-12-06)

The shared `all` runner passed 14 host test executables with sanitizers, Clang static analysis, 50 Dashboard tests, and 24 QEMU test cases across the two NFC suites. The pre-commit hook also passed during the documentation and test-setup commit, including formatting checks on the staged C files.

Connecting the existing tests exposed three small test-code issues: a discarded profile revision, mismatched array/pointer declarations in NFC test stubs, and an increment inside an MQTT test assertion. We corrected these and formatted the three affected test files. No production firmware behavior was changed.

The MQTT/NFC sysbuild, including MCUboot, also completed locally with the temporary signing key and compile-only Memfault placeholder. The temporary private key was deleted. Future local build outputs are written to `build-checks/artifacts/`.
