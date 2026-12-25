# Working on AshlarDisplay

## Branches (Git Flow)

| Branch | Holds | Starts from | Merges into |
|---|---|---|---|
| `main` | Released versions only | | |
| `develop` | The next version; GitHub's default branch | | |
| `feature/<name>` | One change | `develop` | `develop` |
| `release/<version>` | Final fixes before a release | `develop` | `main` and `develop` |
| `hotfix/<version>` | An urgent fix to a released version | `main` | `main` and `develop` |

Merge with `--no-ff`, so each change stays visible as one unit.

`main` and `develop` take changes only through a pull request. The `build` check must pass, and the branch must be up to date. Those two branches cannot be deleted or force-pushed. Other branch names are refused, except `dependabot/…`. A `v*` tag cannot be moved or deleted.

## Checks

Every pull request, and every push to `main` or `develop`, runs `blood check`, the tests, a check of the Scoop and winget manifests, and a build of the x64 app on GitHub (`.github/workflows/ci.yml`). A second job cross-compiles the ARM64 app and plugins. The finished files are attached to the run for 14 days.

The compiler version is pinned in `tools/setup-ci.ps1`. When you move to a newer Blood, change the version and checksum there and update `package.lock` in the same commit.

## Releasing

Versions follow [Semantic Versioning](https://semver.org/). `package.blood` holds the number.

1. Start the release branch: `git switch -c release/0.2.0 develop`
2. Set the version in `package.blood` and `native/version.h`, and add a `## 0.2.0 - 2027-01-31` section to `CHANGELOG.md` and to both files in `docs/changelog/`. See [Release notes](#release-notes).
3. To try it first, tag the branch `v0.2.0-rc.1` and push the tag. It is published as a pre-release. The app does not offer pre-releases, and one does not update itself to the final version of the same number.
4. Open a pull request from the release branch into `main` and merge it with the subject `Release 0.2.0`. Tag that merge `v0.2.0`, then open a pull request from `main` into `develop`.
5. Push the tag.
6. A stable tag then stamps the Scoop and winget manifests from the published checksums. If the repository secret `PACKAGING_TOKEN` is set, it pushes `bucket/ashlardisplay.json` to [sinhong2011/scoop-bucket](https://github.com/sinhong2011/scoop-bucket) and opens the next [microsoft/winget-pkgs](https://github.com/microsoft/winget-pkgs) pull request. The token is a classic personal access token with the `public_repo` and `workflow` scopes. Without it, run `powershell -ExecutionPolicy Bypass -File tools\update-packages.ps1 0.2.0` and publish those files by hand. The first winget version has to be submitted by hand.

The tag starts `.github/workflows/release.yml`. It stops if the tag is not on `main`, or does not match `package.blood` and `CHANGELOG.md`. Otherwise it checks, tests, builds and publishes `AshlarDisplay-<version>-win-x64.exe`, `AshlarDisplay-<version>-win-arm64.exe`, `ashlardisplay.exe`, the plugins, the change logs, the licences and `SHA256SUMS.txt`. ARM64 plugins are named `LG.TV.arm64.dll` and `RAM.lights.arm64.dll`. The updater in 0.4.0 looks for `ashlardisplay.exe`; later x64 versions accept either name, and the ARM64 program takes the ARM64 file. A re-run replaces the files of a release that is already public. A `v*` tag cannot move, so if the packages job fails after the release is public, run the Release workflow by hand and give it that tag.

A hotfix goes the same way from `hotfix/0.2.1`, started from `main`.

The program is not code-signed, so Windows SmartScreen may warn the first time a download is opened.

To make the same files yourself, close AshlarDisplay and run `powershell -ExecutionPolicy Bypass -File tools\package.ps1`. They land in `dist\`. `tools\package.ps1 -Arch arm64` writes the ARM64 files to `dist-arm64\`.

## Release notes

They are for someone deciding whether to update. The English section heads the release page, and the app shows all three languages on its *What's new* page.

- Sort the points under `### Highlights` and `### Fixes`, most important first. These two headings stay in English in every file; the app translates them.
- Open each point in bold with what someone can now do or will notice, then the details: `- **No more black window.** A console window used to open beside the app.`
- Say who is affected and what they need to do, if anything.
- Leave out build, test and release work, and anything a user cannot see.

`tools/release-page.sh` puts the page together: the notes, GitHub's list of changes, then how to install and update.
