# CI analysis

## Workflow configuration

`.github/workflows/kernel-build.yml` runs for pull requests targeting `main`, pushes to `main` or `phase-1/kernel-stability`, and manual dispatch.

QEMU checks run only for pushes to `phase-1/kernel-stability` or manual dispatch with `run_qemu_tests=true`. The active branch `integration/kernel-stability` is not in the push trigger list, so a direct push here will not trigger the workflow. A pull request to `main` should trigger the build job; QEMU requires the configured manual input or the specifically named branch.

## Workflow run lookup

Earlier GitHub Actions lookups for the base commit and selected recent commits returned no runs. This only means those lookups found no associated runs; it does not prove the workflow has never run.

## Follow-up

For automated build validation, open a pull request from this branch to `main`. For QEMU tests, manually dispatch the workflow with `run_qemu_tests=true`. Consider including `integration/kernel-stability` in the push trigger if direct branch CI is desired.

