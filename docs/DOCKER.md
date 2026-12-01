# Develop Questwheel with Docker

Run these commands from the root of a Questwheel checkout. Verification and compilation use Linux containers. USB stays with Chrome or Edge on the computer that the dial is plugged into.

| Host | Setup |
| --- | --- |
| macOS | Start Docker Desktop. Use Terminal in the checkout. Apple Silicon uses the ARM64 tools. |
| Windows | Start Docker Desktop with its WSL 2 backend and Linux containers. Use PowerShell in the checkout, or run the same commands inside a WSL distribution with Docker Desktop integration enabled. Keep the dial attached to Windows for the browser installer. |
| Linux | Install Docker Engine and the Compose plugin. Use a shell with access to your Docker engine. With rootful Docker, run `mkdir -p dist` once to own the output directory. The host browser needs permission to open the dial’s serial port. |

Check that `docker compose version` works and that `docker version` reports a Linux server. The image build needs internet access. If your network requires a PyPI mirror, use `docker compose build --build-arg PIP_INDEX_URL=<your-index-url>` first. The Linux wheel is checked against the same pinned hash regardless of the index.

## Verify

```sh
docker compose run --rm verify
```

Compose builds the verification image on first use. It reads the Lean version from `rules/lean-toolchain`, compiles the proofs, compares the firmware’s dice results with the executable Lean specification, runs the C++ session tests and Python party simulations, and checks the device artwork. The checks run offline after image preparation. Failures return a nonzero exit code.

## Build the firmware

```sh
docker compose run --rm build
```

The first build downloads the ESP32 toolchain and board libraries. On Apple Silicon, Docker reported 10.6 GB for the build image and 3.74 GB for the verification image. Allow additional room for build cache and intermediate files. Later builds reuse the toolchain image and a volume containing the checksum-verified vendor downloads. Source edits are read directly from the checkout. After a Dockerfile or dependency-pin change, run `docker compose build` to refresh both images.

A successful build prints the SHA-256 and exports the development application image to **`dist/Companion.ino.bin`** in your checkout. The same path in Windows Explorer is `dist\Companion.ino.bin`. A failed build leaves any previous output in place; check the command exit status before using that file. The Docker build context excludes private saves and recovery images. The running services mount the source inputs read-only.

## USB installation on the host

For a released build, open the [Questwheel installer](https://colombod.github.io/questwheel/usb/) in desktop Chrome or Edge, choose the dial and follow the orientation check and backup prompts. Windows users select the port in their Windows browser, including when Compose ran in WSL. On Linux, if the browser cannot open the selected port, check serial-port permissions and close any serial monitor holding it.

The public installer selects the published, qualified firmware. The Compose output is an app-only development artifact; the installer’s recovery-file picker expects a full device backup. Neither command flashes hardware or needs Bluetooth, USB passthrough or privileged containers.

**Qualification.** Both commands passed on Apple Silicon using Docker Desktop. The PR verification job also ran on an Ubuntu x86-64 runner. Windows setup is documented pending a native Windows smoke test.
