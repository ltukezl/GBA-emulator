#include <array>
#include <cstdint>
#include <cstring>
#include <vector>

#include "Constants.h"
#include "GBAcpu.h"
#include "Memory/memoryMappedIO.h"
#include "Memory/memoryOps.h"
#include "Timer/timers.h"
#include <Gba-Graphics/Palette/RgbaPalette.h>
#include <Memory/MemoryAreas/BIOS.h>
#include <Memory/MemoryAreas/EWRAM.h>
#include <Memory/MemoryAreas/IWRAM.h>
#include <Memory/MemoryAreas/memoryAreas.h>
#include <Memory/MemoryAreas/OAMRAM.h>
#include <Memory/MemoryAreas/PaletteRAM.h>
#include <Memory/MemoryAreas/SRAM.h>
#include <Memory/MemoryAreas/VRAM.h>

uint32_t systemROMStart = 0x00000000;
uint32_t IoRAMStart = 0x04000000;
uint32_t VRAMStart = 0x06000000;
uint32_t OAMStart = 0x07000000;
uint32_t GamePakStart = 0x08000000;
uint32_t SP_svc = 0x03007F00;
uint32_t SP_irq = 0x03007FA0;
uint32_t SP_usr = 0x03007F00;

constexpr std::array<uint32_t, 16> memsizes = {
    0x4000,    0x4000,    0x40000,   0x8000,    0x400,     0x400,
    0x20000,   0x400,     0x1000000, 0x1000000, 0x1000000, 0x1000000,
    0x1000000, 0x1000000, 0x400000,  0x400000};

uint32_t previousAddress = 0;
extern RgbaPalette PaletteColours;

uint8_t IoRAM[0x801] = {};
std::vector<unsigned char> GamePak;

BIOS systemROM;
ExternalWorkRAM ewram;
InternalWorkRAM iwram;
PaletteRAM paletteram;
VRAM vram;
OAMRAM oamRam;
Sram sram;

std::array<unsigned char*, 16> memoryLayout = {[]() constexpr {
    std::array<unsigned char*, 16> retArray{
        nullptr, nullptr, nullptr, nullptr, IoRAM,   nullptr, nullptr, nullptr,
        nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr};
    retArray[ESystemROM_L] = systemROM.getMemoryPtr();
    retArray[ESystemROM_H] = systemROM.getMemoryPtr();
    retArray[EExternalWorkRAM] = ewram.getMemoryPtr();
    retArray[EInternalWorkRAM] = iwram.getMemoryPtr();
    retArray[EPaletteRAM] = paletteram.getMemoryPtr();
    retArray[EVRAM] = vram.getMemoryPtr();
    retArray[EOAM] = oamRam.getMemoryPtr();
    retArray[ESRAM_L] = sram.getMemoryPtr();
    retArray[ESRAM_H] = sram.getMemoryPtr();

    return retArray;
}()};

void rawWrite16(uint8_t* arr, uint32_t addr, uint16_t val)
{
    uint8_t* place = &arr[addr];
    const auto asU16 = reinterpret_cast<uint16_t*>(place);
    *asU16 = val;
}

void rawWrite32(uint8_t* arr, const uint32_t addr, const uint32_t val)
{
    uint8_t* place = &arr[addr];
    const auto asU32 = reinterpret_cast<uint32_t*>(place);
    *asU32 = val;
}

uint8_t rawLoad8(const uint8_t* arr, const uint32_t addr)
{ return arr[addr]; }

uint16_t rawLoad16(const uint8_t* arr, const uint32_t addr)
{
    const uint8_t* place = &arr[addr];
    const auto asU16 = reinterpret_cast<const uint16_t*>(place);
    return *asU16;
}

uint32_t rawLoad32(const uint8_t* arr, const uint32_t addr)
{
    const uint8_t* place = &arr[addr];
    const auto asU32 = reinterpret_cast<const uint32_t*>(place);
    return *asU32;
}

bool specialWrites(uint32_t mask, uint32_t addr, uint32_t val)
{
    if (mask == EIoRAM && addr == 0x202) { // interrupt flag clear
        uint16_t tmp = rawLoad16(IoRAM, 0x202);
        tmp &= ~val;
        rawWrite16(IoRAM, 0x202, tmp);
        return true;
    } else if (mask == EIoRAM &&
               (addr == 0x100 || addr == 0x104 || addr == 0x108 ||
                addr == 0x10B)) {
        return timerReloadWrite(addr, val);
    } else if (mask == EIoRAM &&
               (addr == 0x102 || addr == 0x106 || addr == 0x10A ||
                addr == 0x10D)) {
        return reloadCounter(addr, val);
    }
    return false;
}

uint32_t clampAddress(uint32_t mask, uint32_t address)
{
    address %= memsizes[mask];
    if (mask == EVRAM && address >= 0x18000) {
        address -= 0x8000;
    }

    return address;
}

void DmaIncreasing(uint32_t dmaNumber,
                   MemoryAddress destination,
                   MemoryAddress source,
                   const uint32_t size)
{
    if (destination.mask == EPaletteRAM) {
        vram.m_observer.setAll();
        paletteram.m_accessed = 1;
        paletteram.m_accessedPaletteColour.set();
    }

    if (destination.mask == EVRAM || source.mask == EOAM) {
        vram.m_observer.setAll();
    }

    const uint32_t destination_clamped =
        clampAddress(destination.mask, destination.alignedMasked32b());
    const uint32_t source_clamped =
        clampAddress(source.mask, source.alignedMasked32b());

    if (source.mask > EGamePak6 && dmaNumber != 0) {
        uint8_t sramVal = sram.read8(source.alignedMasked32b());
        memset(&memoryLayout[destination.mask][destination_clamped], sramVal,
               size * 4);
    } else if (source.mask > EGamePak6 && dmaNumber == 0) {
        memset(&memoryLayout[destination.mask][destination_clamped], 0,
               size * 4);
    } else {
        memcpy(&memoryLayout[destination.mask][destination_clamped],
               &memoryLayout[source.mask][source_clamped], size * 4);
    }
}

void writeToAddress(const uint32_t address, const uint8_t value)
{
    const MemoryAddress memDecoder{address};

    if (memDecoder.mask == ESystemROM_L || memDecoder.mask == ESystemROM_H) {
        systemROM.write8(memDecoder, value);
        return;
    }

    if (memDecoder.mask == EExternalWorkRAM) {
        ewram.write8(memDecoder, value);
        return;
    }

    if (memDecoder.mask == EInternalWorkRAM) {
        iwram.write8(memDecoder, value);
        return;
    }

    if (memDecoder.mask == EIoRAM) {
        if (memDecoder.address > memsizes[memDecoder.mask]) {
            return;
        }
        if (specialWrites(4, address, value)) {
            return;
        }
        IoRAM[memDecoder.address] = value;
        return;
    }

    if (memDecoder.mask == EPaletteRAM) {
        vram.m_observer.setAll();
        paletteram.write8(memDecoder, value);
        return;
    }

    if (memDecoder.mask == EVRAM) {
        vram.write8(memDecoder, value);
        return;
    }

    if (memDecoder.mask == EOAM) {
        oamRam.write8(memDecoder, value);
        return;
    }

    if (memDecoder.mask >= EGamePak1 && memDecoder.mask <= EGamePak6) {
        return;
    }

    if (memDecoder.mask == ESRAM_L || memDecoder.mask == ESRAM_H) {
        sram.write8(memDecoder, value);
        return;
    }
}

void writeToAddress16(const uint32_t address, const uint16_t value)
{
    const MemoryAddress memDecoder{address};

    if (memDecoder.mask == ESystemROM_L || memDecoder.mask == ESystemROM_H) {
        systemROM.write16(memDecoder, value);
        return;
    }

    if (memDecoder.mask == EExternalWorkRAM) {
        ewram.write16(memDecoder, value);
        return;
    }

    if (memDecoder.mask == EInternalWorkRAM) {
        iwram.write16(memDecoder, value);
        return;
    }

    if (memDecoder.mask == EIoRAM) {
        if (memDecoder.address > memsizes[memDecoder.mask]) {
            return;
        }
        if (specialWrites(4, memDecoder.address, value)) {
            return;
        }

        uint8_t* place = &IoRAM[memDecoder.address];
        const auto asU16 = reinterpret_cast<uint16_t*>(place);
        *asU16 = value;
        return;
    }

    if (memDecoder.mask == EPaletteRAM) {
        vram.m_observer.setAll();
        paletteram.write16(memDecoder, value);
        return;
    }

    if (memDecoder.mask == EVRAM) {
        vram.write16(memDecoder, value);
        return;
    }

    if (memDecoder.mask == EOAM) {
        oamRam.write16(memDecoder, value);
        return;
    }

    else if (memDecoder.mask >= EGamePak1 && memDecoder.mask <= EGamePak6) {
        return;
    }

    if (memDecoder.mask == ESRAM_L || memDecoder.mask == ESRAM_H) {
        sram.write16(memDecoder, value);
        return;
    }
}

void writeToAddress32(const uint32_t address, const uint32_t value)
{
    const MemoryAddress memDecoder{address};

    if (memDecoder.mask == ESystemROM_L || memDecoder.mask == ESystemROM_H) {
        systemROM.write32(memDecoder, value);
        return;
    }

    if (memDecoder.mask == EExternalWorkRAM) {
        ewram.write32(memDecoder, value);
        return;
    }

    if (memDecoder.mask == EInternalWorkRAM) {
        iwram.write32(memDecoder, value);
        return;
    }

    if (memDecoder.mask == EIoRAM) {
        if (memDecoder.address > memsizes[memDecoder.mask]) {
            return;
        }

        uint8_t* place = &IoRAM[memDecoder.address];
        const auto asU32 = reinterpret_cast<uint32_t*>(place);
        *asU32 = value;
        return;
    }

    if (memDecoder.mask == EPaletteRAM) {
        vram.m_observer.setAll();
        paletteram.write32(memDecoder, value);
        return;
    }

    if (memDecoder.mask == EVRAM) {
        vram.write32(memDecoder, value);
        return;
    }

    if (memDecoder.mask == EOAM) {
        oamRam.write32(memDecoder, value);
        return;
    }

    else if (memDecoder.mask >= EGamePak1 && memDecoder.mask <= EGamePak6) {
        return;
    }

    if (memDecoder.mask == ESRAM_L || memDecoder.mask == ESRAM_H) {
        sram.write32(memDecoder, value);
        return;
    }
}

uint8_t loadFromAddress(uint32_t address, const bool free)
{
    const MemoryAddress memDecoder{address};

    if (memDecoder.mask == ESystemROM_L || memDecoder.mask == ESystemROM_H) {
        return systemROM.read8(r, memDecoder);
    }

    if (memDecoder.mask == EExternalWorkRAM) {
        return ewram.read8(memDecoder);
    }

    if (memDecoder.mask == EInternalWorkRAM) {
        return iwram.read8(memDecoder);
    }

    if (memDecoder.mask == EIoRAM) {
        if (memDecoder.address > memsizes[memDecoder.mask]) {
            return 0;
        }
        return IoRAM[memDecoder.address];
    }

    if (memDecoder.mask == EPaletteRAM) {
        return paletteram.read8(memDecoder);
    }

    if (memDecoder.mask == EVRAM) {
        return vram.read8(memDecoder);
    }

    if (memDecoder.mask == EOAM) {
        return oamRam.read8(memDecoder);
    }

    if (memDecoder.mask >= EGamePak1 && memDecoder.mask <= EGamePak6) {
        return GamePak[memDecoder.address];
    }

    if (memDecoder.mask == ESRAM_L || memDecoder.mask == ESRAM_H) {
        return sram.read8(memDecoder);
    }

    if (memDecoder.mask > ESRAM_H) {
        return 0;
    }

    return 0;
}

uint32_t loadFromAddress16(uint32_t address, const bool free)
{
    const MemoryAddress memDecoder{address};

    if (memDecoder.mask == ESystemROM_L || memDecoder.mask == ESystemROM_H) {
        return systemROM.read16(r, memDecoder);
    }

    if (memDecoder.mask == EExternalWorkRAM) {
        return ewram.read16(memDecoder);
    }
    if (memDecoder.mask == EInternalWorkRAM) {
        return iwram.read16(memDecoder);
    }

    if (memDecoder.mask == EIoRAM) {
        if (memDecoder.address > memsizes[memDecoder.mask]) {
            return 0;
        }
        const uint16_t ret =
            (IoRAM[memDecoder.address + 1] << 8 | IoRAM[memDecoder.address]);
        return ret;
    }

    if (memDecoder.mask == EPaletteRAM) {
        return paletteram.read16(memDecoder);
    }
    if (memDecoder.mask == EVRAM) {
        return vram.read16(memDecoder);
    }

    if (memDecoder.mask == EOAM) {
        return oamRam.read16(memDecoder);
    }

    if (memDecoder.mask >= EGamePak1 && memDecoder.mask <= EGamePak6) {
        const uint16_t ret = (GamePak[memDecoder.address + 1] << 8 |
                              GamePak[memDecoder.address]);
        return ret;
    }

    if (memDecoder.mask == ESRAM_L || memDecoder.mask == ESRAM_H) {
        return sram.read16(memDecoder);
    }

    return 0;
}

uint32_t loadFromAddress32(uint32_t address, const bool free)
{
    const MemoryAddress memDecoder{address};

    if (memDecoder.mask == ESystemROM_L || memDecoder.mask == ESystemROM_H) {
        return systemROM.read32(r, memDecoder);
    }

    if (memDecoder.mask == EExternalWorkRAM) {
        return ewram.read32(r, memDecoder);
    }

    if (memDecoder.mask == EInternalWorkRAM) {
        return iwram.read32(r, memDecoder);
    }

    if (memDecoder.mask == EIoRAM) {
        if (memDecoder.address > memsizes[memDecoder.mask]) {
            return 0;
        }
        const uint32_t ret =
            (IoRAM[memDecoder.address + 3] << 24 |
             IoRAM[memDecoder.address + 2] << 16 |
             IoRAM[memDecoder.address + 1] << 8 | IoRAM[memDecoder.address]);
        return ret;
    }

    if (memDecoder.mask == EPaletteRAM) {
        return paletteram.read32(r, memDecoder);
    }
    if (memDecoder.mask == EVRAM) {
        return vram.read32(r, memDecoder);
    }

    if (memDecoder.mask == EOAM) {
        return oamRam.read32(r, memDecoder);
    }

    if (memDecoder.mask >= EGamePak1 && memDecoder.mask <= EGamePak6) {
        const uint32_t ret = (GamePak[memDecoder.address + 3] << 24 |
                              GamePak[memDecoder.address + 2] << 16 |
                              GamePak[memDecoder.address + 1] << 8 |
                              GamePak[memDecoder.address]);
        return ret;
    }

    if (memDecoder.mask == ESRAM_L || memDecoder.mask == ESRAM_H) {
        return sram.read32(r, memDecoder);
    }

    return 0;
}

void memoryInits()
{
    // writeToAddress32(0, 0xe129f000);
    rawWrite32(IoRAM, 0x800, 0x0D000020);
    GamePak.reserve(0x2000000);
    GamePak.resize(0x2000000);
    memoryLayout[EGamePak1] = GamePak.data();
    memoryLayout[EGamePak2] = &GamePak[0x1000000];
    memoryLayout[EGamePak3] = GamePak.data();
    memoryLayout[EGamePak4] = &GamePak[0x1000000];
    memoryLayout[EGamePak5] = GamePak.data();
    memoryLayout[EGamePak6] = &GamePak[0x1000000];
    vram.m_observer.setAll();
}
