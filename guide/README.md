# Player guides on GitHub Pages

On the dial, tap the top status arc and open **Firmware** to see the installed version. Each published firmware has its own illustrated manual at `guide/vX.Y.Z/` with installation at `install.html`, released features at `features.html`, and book coverage at `guide/vX.Y.Z/rules.html`. The home page highlights the highest stable version. Earlier guides sit in a collapsed archive and each archived page points to its current counterpart. Put the permanent matching guide URL in each GitHub Release's notes.

## Preview on a computer

Install Python 3 and Pandoc 3. Run these commands from the repository root and open [the local preview](http://localhost:8771/).

```sh
python3 tools/build_player_guide.py --preview
python3 -m http.server 8771 --bind 127.0.0.1 --directory .build/player-guide-preview
```

Preview pages use the working copy and visibly identify the development build. The **USB installer** link opens the combined cable check, factory installer and preserving USB migration flow. It serves pinned first-install assets for the supported factory demo. The configuration page identifies compatible running dials and can pulse the selected unit. Both transports use the same controls in `firmware/phone/`. The USB page checks firmware capabilities before enabling artwork. The factory route checks for one returning USB device while the other authorized ports remain connected. It verifies the board and factory signatures before offering a two-pass recovery download. The current kit installs release 0.1.8 directly. A healthy first boot must report build e4a9e8b38. The build verifies the pinned Espressif library and release files on download. Run the USB checks against the same packaged files with <code>COMPANION_USB_SITE=.build/player-guide-preview/usb node --test tools/check_usb*.mjs</code>. The English manual covers the dial's English, Italian and Spanish language settings.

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

### Publish a correction to installation instructions

Include the corrected installation page, preparation script and images in a PR. Give each correction its own annotated tag, such as `guide-v0.1.5-usb.1`, and set the matching firmware entry in `INSTALL_REVISIONS` to its full `refs/tags/...` name. After merging, tag the reviewed revision and push the new tag before dispatching Pages. Keep published correction tags fixed. The installation page and its referenced assets are read from that tag. For a correction to the manual, feature list or rules, use a separate annotated tag in `PLAY_REVISIONS` (for example `guide-v0.1.7-play.1`). Those pages and their images come from the pinned correction. Other releases continue to use their own tagged text. Publish the reviewed correction tag before dispatching Pages.

For 0.1.5 the distribution release supplies `first-usb-0.1.5.zip`. Pages verifies its SHA-256 and serves it beside the versioned installation page. To qualify a local build before uploading the ZIP, place the tested archive at `.build/first-usb-0.1.5.zip` and build with `--published`. After merging and uploading the release asset, run **Publish player guides** on `main`. From the live home page choose **Install or update**, download the ZIP, and compare all four flash images and `flash_args` against the hardware qualification kit. Follow **Reproduce the installer files** to verify the hosted preparation script independently.

After the clean history rewrite and first release, protect `main` with an active branch rule requiring a pull request for every change, including administrator changes. Block force pushes and deletion. Subsequent releases use tags on merged commits.
