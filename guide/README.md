# Player guides on GitHub Pages

On the dial, tap the top status arc and open **Firmware** to see the installed version. Each published firmware has its own illustrated manual at `guide/vX.Y.Z/` with installation at `install.html`, released features at `features.html`, and book coverage at `guide/vX.Y.Z/rules.html`. The home page highlights the highest stable version. Earlier guides sit in a collapsed archive and each archived page points to its current counterpart. Put the permanent matching guide URL in each GitHub Release's notes.

## Preview on a computer

Install Python 3 and Pandoc 3. Run these commands from the repository root and open [the local preview](http://localhost:8771/).

```sh
python3 tools/build_player_guide.py --preview
python3 -m http.server 8771 --bind 127.0.0.1 --directory .build/player-guide-preview
```

Preview pages use the working copy and visibly identify the development build. The **USB installer** link opens the combined cable check, factory installer and preserving USB migration flow. It serves pinned first-install assets for the supported factory demo. The configuration page identifies compatible running dials and can pulse the selected unit. Both transports use the same controls in `firmware/phone/`. The USB page checks firmware capabilities before enabling artwork. The factory route checks for one returning USB device while the other authorized ports remain connected. It verifies the board and factory signatures before reading the recovery image twice. It reopens the saved file to verify it. Browsers without direct file saving use download and reselect. Fresh installs from any guide use the stable release GitHub designates Latest. The browser displays its version and verifies its build ID on first boot. The build verifies the pinned Espressif library and release files on download. Run the USB checks against the same packaged files with <code>COMPANION_USB_SITE=.build/player-guide-preview/usb node --test tools/check_usb*.mjs</code>. The English manual covers the dial's English, Italian and Spanish language settings.

The default USB page also serves the same-dial player-data utility. Give any breaking release an exact source-to-destination migration, test it before publication, and keep a verified export ahead of installation. The current guide shows real browser controls with a synthetic dial. [Data migration qualification](../docs/FIRMWARE-UPDATES.md#player-data-migrations-for-breaking-releases)

## Artwork in the illustrated setup guide

The phone and USB screenshots use the same compiled controls and a fictional druid named Birch. Her portrait is a guide fixture. The firmware uses each player's own saved images. The shared layout is in `firmware/phone/setup.css`. Open a character to see the saved portrait and background, then capture the same row at desktop and phone widths.

[Birch portrait](birch-portrait.jpg) was generated with OpenAI ImageGen and resized to a 360-pixel JPEG for the guide. The setup page made the 128-pixel crop shown in the screenshots. Generation prompt:

> Original square character portrait for the D&D Companion player manual. Birch is an older female woodland druid with umber skin, short silver curls, hazel eyes and a weathered moss-green hood fastened with a small copper leaf. Straight-on head and shoulders, face centered in the middle third, sculpted light on the eyes, restrained gouache brushwork, dark quiet forest background. The face must read clearly in a 128-pixel round crop. No lettering, UI, border or logos.

## Publish a qualified release's guide

1. Set **Settings → Pages → Source → GitHub Actions**. Put the guide workflow on the default branch before cutting the release. The `github-pages` environment can keep its default-branch deployment restriction. [GitHub Pages publishing sources](https://docs.github.com/en/pages/getting-started-with-github-pages/configuring-a-publishing-source-for-your-github-pages-site)
2. Replace the single plain-text paragraph under `## What’s new in X.Y.Z` in `docs/FEATURES.md` with what changed since the preceding stable firmware. Keep `## What works today` limited to shipped player actions and put proposals in `docs/FEATURE-DESIGN.md`. The build checks the release heading against the published version and reuses its paragraph on the home page. Include the workflow, manual, `docs/INSTALL.md`, marked player sections in `docs/FEATURES.md` and `docs/RULES.md`, screenshots and `firmware/VERSION` in the release commit. Tag that commit `vX.Y.Z`. Keep published tags fixed so links continue to describe the firmware players installed.
3. After qualification, publish the stable GitHub Release against that tag in `colombod/dnd-companion`. Publication starts **Publish player guides**, which requests a build and deployment from the default branch. To retry, use **Actions → Publish player guides → Run workflow** on that branch. Only stable releases enter the guide index. The firmware distribution feed has its own publication step. [GitHub release events](https://docs.github.com/en/actions/reference/workflows-and-actions/events-that-trigger-workflows#release)
4. Open the URL returned by the Pages deployment, choose the released version, and follow a setup link and a spell link. Check that the previous version still opens at its original URL.

The job enumerates published stable firmware releases in the source repository, reads each matching tag, and builds the manual and its referenced guide images from that tag. A mismatch with `firmware/VERSION`, a missing asset or an empty release list stops the build. Only the generated site directory is uploaded.

While 0.1.12 is the latest stable release, its manual links to a separate **0.1.13 development gesture preview**. The link opens the gesture reference within the development manual so spell, dice and setup examples use the same controls throughout. Published firmware guides still describe their tagged builds.

### Publish a correction to installation instructions

Use an annotated correction tag and pin its full ref in `INSTALL_REVISIONS` or `PLAY_REVISIONS` before dispatching Pages. The firmware tag stays fixed. The public guide index begins at v0.1.11. Earlier development releases stay outside the player guide.

## Build the first-install kit

After packaging the release app, run `python3 tools/build_first_usb.py .build/releases/<version>`. It verifies the app against the manifest and the boot files against their pinned digests, prepares a fresh app0 selector, and produces the reproducible `first-usb-<version>.zip`. Attach the kit, app binary and manifest to the same GitHub release. Pages resolves GitHub Latest, verifies the three release asset digests and checks that the factory app matches the OTA app. It derives the build ID from the app. A missing or mismatched kit stops deployment. The browser checks GitHub Latest again before writing, including when the player has kept an older installer tab open.

Protect the default branch with a pull-request requirement and publish firmware from tags on merged commits.
