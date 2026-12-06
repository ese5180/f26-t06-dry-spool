# Git Hooks and continuous integration

We reuse the existing firmware and Dashboard tests through `scripts/ci/check.py`.

## Checks

- `host`: 14 existing host C test executables, with AddressSanitizer and UndefinedBehaviorSanitizer. These cover fan control, calibration, profiles, shell commands, telemetry mapping, baseline persistence, scale and environment handling, cloud events, MQTT recovery and OTA request handling.
- `analyze`: Clang static analysis of the same host test translation units and their linked project sources. It does not analyze all embedded-only code or third-party cJSON.
- `ztest`: both existing NFC Ztest suites on `qemu_cortex_m3`, using Nordic SDK v3.4.0. The runner requires both suites to execute and pass, rather than accepting a build-only result.
- `mobile`: the existing Node test suite in `mobile/test/`, using installed dependencies.
- `format`: clang-format checks changed project C/C++ files under `firmware/src/` and `firmware/tests/` against `.clang-format`. Locally it checks staged files; CI compares the pushed range or PR base with HEAD. Existing untouched files are not reformatted.
- `build`: a sysbuild of the nRF7002 DK MQTT + NFC + NFC scale-trigger configuration, including MCUboot. It generates and deletes a temporary ECDSA-P256 signing key and uses an all-zero, nonfunctional Memfault project-key placeholder from `scripts/ci/firmware.conf` to satisfy the SDK compile-time check. HEX files are build evidence, not releases for devices provisioned with the team's signing key.

`all` runs format, host, analyze, mobile and ztest. Firmware build is a separate CI step. Logs and generated files go under ignored `build-ci/`.

## Local setup

Install NCS v3.4.0 with its matching toolchain, Clang/clang-format, Python 3, Node 24, and the pnpm version specified by `mobile/package.json`. Install Dashboard dependencies with `pnpm install --frozen-lockfile` from `mobile/`.

For the Nordic desktop installation on this Mac, run from the repository root:

```sh
python3 scripts/ci/install-hooks.py \
  --ncs-root /opt/nordic/ncs/v3.4.0 \
  --toolchain-root /opt/nordic/ncs/toolchains/ccc010f809
python3 scripts/ci/check.py all
```

Use your own SDK/toolchain paths on another computer. The installer saves paths in this clone's Git configuration and sets `core.hooksPath=.githooks`; every new clone needs setup. It refuses to replace another configured hooks directory. With an already activated Nordic shell, omit `--toolchain-root`. `NCS_ROOT` and `NCS_TOOLCHAIN_ROOT` environment variables override the saved paths.

The pre-commit hook checks staged whitespace and runs `all`. Stage or stash implementation/check-file edits and stage new implementation/check files before committing so the tested working tree matches the code being committed. Missing tools or failing checks stop the commit. It does not build firmware, contact devices or flash hardware. To format a changed C file, use `clang-format -i path/to/file.c`, then stage it again. Avoid committing partially staged implementation files.

## GitHub Actions

`.github/workflows/checks.yml` runs on pushes to `main` and `feature/**`, pull requests, and manual dispatch. The firmware job uses Nordic's v3.4.0 toolchain container and fetches the matching SDK. It runs formatting, host tests, static analysis, QEMU Ztests and the signed test build. A separate Node 24 job installs locked Dashboard dependencies and runs its existing tests. These checks need no project credentials or team signing key.

Actions uploads logs, test reports, static-analysis reports and generated HEX files with a 14-day retention period, including available failure logs. A successful local run does not establish a successful GitHub Actions run: after publishing the configuration, inspect both jobs in the repository's Actions tab. Branch protection is a separate GitHub setting and is not configured by these files.

## Local verification (2026-12-06)

The shared `all` runner passed 14 host test executables with sanitizers, Clang static analysis, 50 Dashboard tests, and 24 QEMU test cases across the two NFC suites. The three changed C test files also passed an explicit clang-format check; the staged-file format check had no files because these edits were not staged. The pre-commit guard was checked and correctly rejected unstaged implementation edits. No commit was created to exercise the hook.

Connecting the existing tests exposed three small test-code issues: a discarded profile revision, mismatched array/pointer declarations in NFC test stubs, and an increment inside an MQTT test assertion. We corrected these and formatted the three affected test files. No production firmware behavior was changed.

The MQTT/NFC sysbuild, including MCUboot, also completed locally with the temporary signing key and CI-only Memfault placeholder. Generated HEX evidence is in `build-ci/artifacts/`; the temporary private key was deleted. The GitHub-hosted Linux/container run remains unverified until the workflow is pushed.
