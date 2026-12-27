# Releasing from your own machine

This is for publishing a release of the fork without GitHub Actions, which is turned off there. It does by hand what `.github/workflows/build.yml` does. The publish step (step 4) hasn't been tried yet.

## 1. Tag the commit

Buildroot takes DuetScreen's version from `git describe`, so tag before building. From a clean checkout of the commit to release:

```sh
git tag -a v2.0.0-jay.1 -m "v2.0.0-jay.1"
```

## 2. Build

In the devcontainer (see [GETTING_STARTED.md](GETTING_STARTED.md)), with the tagged commit checked out:

```sh
python3 scripts/build.py --clean --image
python3 scripts/create_upgrade.py
```

The files to publish are then:

| File | Publish as | What it is |
| --- | --- | --- |
| `out/DuetScreen.tar.gz` | `DuetScreen.tar.gz` | The update to install from USB |
| `../buildroot-duetscreen/output/images/sdcard.img` | `sdcard.img` | The SD card image |
| `../buildroot-duetscreen/output/images/update.tar.gz` | `nand_update.tar.gz` | The update of the whole firmware |

## 3. Check it on a screen

Install it on a screen before publishing, and check that Settings shows the tag as the version. [MANUAL_TESTING.md](MANUAL_TESTING.md) lists what the automated tests can't cover.

## 4. Publish

Push the tag, write the notes, and create the release with the three files, copied into one folder under the names above:

```sh
git push origin v2.0.0-jay.1
python3 scripts/release_notes.py > notes.md
gh release create v2.0.0-jay.1 --repo jaysuk/DuetScreen --prerelease --notes-file notes.md DuetScreen.tar.gz sdcard.img nand_update.tar.gz
```

Always give `--repo`: in a fork, `gh` may otherwise pick the upstream repository.
