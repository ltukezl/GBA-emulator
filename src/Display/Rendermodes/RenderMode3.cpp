#include "Gba-Graphics/Rendermodes/RenderMode3.h"
#include "Gba-Graphics/Palette/RgbaPalette.h"
#include "Memory/memoryOps.h"

void RenderMode3::draw(finalImageColored& img, const uint32_t line)
{
    if (line >= 160) {
        return;
    }
    uint32_t startAddr = line * 240 * 2;

    for (size_t i = 0; i < 240; i++) {
        const ColorPaletteRam* colorPaletteRam =
            (ColorPaletteRam*)&vram[startAddr];
        const uint32_t redScaled = colorPaletteRam->red * _scalar;
        const uint32_t greenScaled = colorPaletteRam->green * _scalar;
        const uint32_t blueScaled = colorPaletteRam->blue * _scalar;
        img[line][i].r = redScaled;
        img[line][i].b = blueScaled;
        img[line][i].g = greenScaled;
        img[line][i].a = 255;
        startAddr += 2;
    }
}

void RenderMode3::draw(finalImageColored& img,
                       const uint32_t y,
                       const uint32_t x)
{
    uint32_t startAddr = y * 240 * 2 + x;

    const ColorPaletteRam* colorPaletteRam = (ColorPaletteRam*)&vram[startAddr];
    const uint32_t redScaled = colorPaletteRam->red * _scalar;
    const uint32_t greenScaled = colorPaletteRam->green * _scalar;
    const uint32_t blueScaled = colorPaletteRam->blue * _scalar;
    img[y][x].r = redScaled;
    img[y][x].b = blueScaled;
    img[y][x].g = greenScaled;
    img[y][x].a = 255;
    startAddr += 2;
}
