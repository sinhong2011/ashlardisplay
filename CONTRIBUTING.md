# Working on AshlarDisplay

## Branches (Git Flow)

| Branch | Holds | Starts from | Merges into |
|---|---|---|---|
| `main` | Released versions only | | |
| `develop` | The next version | | |
| `feature/<name>` | One change | `develop` | `develop` |
| `release/<version>` | Final fixes before a release | `develop` | `main` and `develop` |
| `hotfix/<version>` | An urgent fix to a released version | `main` | `main` and `develop` |

Merge with `--no-ff`, so each change stays visible as one unit.

## Checks

Every pull request, and every push to `main` or `develop`, runs the tests and builds the app on GitHub (`.github/workflows/ci.yml`). The finished files are attached to the run for 14 days.

The compiler version is pinned in `tools/setup-ci.ps1`. When you move to a newer Blood, change the version and checksum there and update `package.lock` in the same commit.

## Releasing

Versions follow [Semantic Versioning](https://semver.org/). `package.blood` holds the number.

1. Start the release branch: `git switch -c release/0.2.0 develop`
2. Set the version in `package.blood` and `native/version.h`, and add a `## 0.2.0 - 2027-01-31` section to `CHANGELOG.md` and to both files in `docs/changelog/`. See [Release notes](#release-notes).
3. To try it first, tag the branch `v0.2.0-rc.1` and push the tag. It is published as a pre-release. The app does not offer pre-releases, and one does not update itself to the final version of the same number.
4. Merge into `main`, tag that merge `v0.2.0`, then merge `main` back into `develop`.
5. Push `main`, `develop` and the tag.

The tag starts `.github/workflows/release.yml`. It stops if the tag is not on `main`, or does not match `package.blood` and `CHANGELOG.md`. Otherwise it tests, builds and publishes `ashlardisplay.exe`, the plugins, the change logs, the licences and `SHA256SUMS.txt`. The updater in the app relies on these names.

A hotfix goes the same way from `hotfix/0.2.1`, started from `main`.

The program is not code-signed, so Windows SmartScreen may warn the first time a download is opened.

To make the same files yourself, close AshlarDisplay and run `powershell -ExecutionPolicy Bypass -File tools\package.ps1`. They land in `dist\`.

## Release notes

They are for someone deciding whether to update. The English section heads the release page, and the app shows all three languages on its *What's new* page.

- Sort the points under `### Highlights` and `### Fixes`, most important first. These two headings stay in English in every file; the app translates them.
- Open each point in bold with what someone can now do or will notice, then the details: `- **No more black window.** A console window used to open beside the app.`
- Say who is affected and what they need to do, if anything.
- Leave out build, test and release work, and anything a user cannot see.

`tools/release-page.sh` puts the page together: the notes, GitHub's list of changes, then how to install and update.
