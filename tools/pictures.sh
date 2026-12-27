#!/bin/sh
# Fetches the pictures of data/de/items.txt from Noto Emoji. Needs curl and ImageMagick.
set -e
cd "$(dirname "$0")/.."
# shellcheck disable=SC2016 # the inner shell expands it
{
    grep -v '^#' data/de/items.txt | cut -d '|' -f 1,2 | tr '|' ' '
    # Badges of the missions
    echo "badge-count 1f522
badge-odd 1f50d
badge-rhyme 1f3b5
badge-sound 1f442
badge-syllable 1f44f
badge-trace 270f
badge-paint 1f3a8"
} | xargs -P 8 -L 1 sh -ec '
    [ ! -e "data/img/$0.png" ] || exit 0
    tag=v2026-09-24-unicode18_0
    file=$(mktemp)
    trap "rm -f $file" EXIT
    curl -sSfL -o "$file" "https://raw.githubusercontent.com/googlefonts/noto-emoji/$tag/2D/png/512/emoji_u$1.png"
    magick "$file" -resize 256x256 -strip "data/img/$0.png"'
