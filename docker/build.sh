set -eu
python3 tools/build_picker.py
# Publish the completed output atomically so failed builds preserve the last binary.
tmp=$(mktemp /output/.questwheel-XXXXXX)
trap 'rm -f "$tmp"' EXIT
cp .build/bin/Companion.ino.bin "$tmp"
chmod 644 "$tmp"
mv "$tmp" /output/Companion.ino.bin
sha256sum /output/Companion.ino.bin
