#!/usr/bin/env bash
# Usage: bash capture.sh <esp-bsp checkout> <LVGL 9.3 checkout> <work directory>
# Requires cmake, ninja, a C/C++ compiler, and Python with Pillow, pypng and lz4.
set -eu
here=$(cd "$(dirname "$0")" && pwd)
projects=$(realpath "$here/../../projects")
bsp=$(realpath "$1")
lvgl=$(realpath "$2")
mkdir -p "$3"
work=$(realpath "$3")
sed -e '0,/#if 0/s//#if 1/' -e 's/#define LV_COLOR_DEPTH 16/#define LV_COLOR_DEPTH 32/' "$lvgl/lv_conf_template.h" > "$work/lv_conf.input"
cmp -s "$work/lv_conf.input" "$work/lv_conf.h" || cp "$work/lv_conf.input" "$work/lv_conf.h"
cmake -G Ninja -S "$lvgl" -B "$work/build" -DLV_BUILD_CONF_PATH="$work/lv_conf.h"
cmake --build "$work/build" --target lvgl --parallel 3
for slug in core-display-rotation core2-display; do
    example=display
    flags=()
    sources=()
    assets=(esp_logo esp_text)
    if [ "$slug" = core-display-rotation ]; then
        example=display_rotation
        flags+=(-DROTATION_DEMO)
        assets=(esp_logo)
    else
        sources+=("$bsp/examples/display/main/lvgl_demo_ui.c")
    fi
    demo="$bsp/examples/$example/main"
    mkdir -p "$work/$slug" "$projects/$slug/images"
    cd "$work/$slug"
    for asset in "${assets[@]}"; do
        python3 "$lvgl/scripts/LVGLImage.py" --ofmt=C --cf=ARGB8888 --compress=NONE -o . "$demo/images/$asset.png"
        sources+=("$asset.c")
    done
    cc -std=gnu11 -DLV_LVGL_H_INCLUDE_SIMPLE -DLV_CONF_INCLUDE_SIMPLE -I"$work" "${flags[@]}" -I"$lvgl" -I"$here" -I"$demo" "$here/capture.c" "${sources[@]}" "$work/build/lib/liblvgl.a" -lstdc++ -lm -o capture
    ./capture
    python3 - "$projects/$slug/images" <<'END'
from pathlib import Path
import sys
from PIL import Image
for frame in Path('.').glob('*.ppm'):
    image = Image.open(frame)
    # The panel stays landscape while LVGL's logical coordinate system rotates.
    rotation = {'rotation-90': Image.Transpose.ROTATE_270, 'rotation-180': Image.Transpose.ROTATE_180}
    if frame.stem in rotation:
        image = image.transpose(rotation[frame.stem])
    image.save(Path(sys.argv[1]) / (frame.stem + '.png'))
END
done
