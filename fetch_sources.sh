#!/bin/sh
# fetch_sources.sh - fetch the upstream source trees this port
# builds against, at the exact revisions used for development.
#
# They are deliberately NOT vendored into this repository:
# both are large upstream projects with their own repositories
# and licenses (Circle: GPLv3, IchigoJam_BASIC: MIT), and
# pinning the revisions here keeps this repository limited to
# the port's own code while staying fully reproducible.
#
# After running this script, this directory contains:
#   circle/              (rsta2/circle, Circle 51.1.1 - used by
#                         cardputerzero-basic/ and zero2-basic/,
#                         both 64-bit: configure -r 3)
#   circle-rpi1/         (same Circle commit - used by
#                         zerow-basic/, 32-bit: configure -r 1;
#                         the original Raspberry Pi Zero W's
#                         ARM11 core cannot run 64-bit kernels)
#   ichigojam-firm/      (Canon-boy4 fork of the official
#                         IchigoJam/ichigojam-firm)
#   cardputerzero-basic/, zero2-basic/, zerow-basic/
#                        (this port, already present)
# which is the layout the basic/ Makefiles expect.

set -e
cd "$(dirname "$0")"

CIRCLE_COMMIT=20bc3101116de089a9a6deb6d5d909725cbf26be
ICHIGOJAM_COMMIT=f9a6dd8c82984b9d45147c345b2e77faea76d8d4

fetch_circle() {
	dest="$1"
	if [ ! -d "$dest/.git" ]; then
		git clone https://github.com/rsta2/circle.git "$dest"
	fi
	git -C "$dest" fetch origin "$CIRCLE_COMMIT" || true
	git -C "$dest" checkout "$CIRCLE_COMMIT"
}

fetch_circle circle
fetch_circle circle-rpi1

if [ ! -d ichigojam-firm/.git ]; then
	git clone https://github.com/Canon-boy4/ichigojam-firm.git ichigojam-firm
fi
git -C ichigojam-firm fetch origin "$ICHIGOJAM_COMMIT" || true
git -C ichigojam-firm checkout "$ICHIGOJAM_COMMIT"

echo "Done. circle / circle-rpi1 / ichigojam-firm are at the pinned revisions."
echo "Build: circle (64-bit) for cardputerzero-basic + zero2-basic,"
echo "       circle-rpi1 (32-bit) for zerow-basic - see docs/."
