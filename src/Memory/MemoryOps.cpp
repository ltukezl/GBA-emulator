#include <array>
#include <cstdint>
#include <cstring>
#include <vector>

#include "Arm/armopcodes.h"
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

bool isInterrupt()
{
    return r.m_cpsr.mode == CpuModes_t::ESUPER ||
        r.m_cpsr.mode == CpuModes_t::EIRQ;
}

void calculateCycles(uint32_t address, bool isSequental)
{
    if (isSequental) {
        if (address >= 0xC000000) {
            cycles += WS2Second[waitStateControl->waitstate2Second];
        } else if (address >= 0xA000000) {
            cycles += WS1Second[waitStateControl->waitstate2Second];
        } else if (address >= 0x8000000) {
            cycles += WS0Second[waitStateControl->waitstate2Second];
        }
    } else {
        if (address >= 0xC000000) {
            cycles += firstAccessCycles[waitStateControl->waitstate2First];
        } else if (address >= 0xA000000) {
            cycles += firstAccessCycles[waitStateControl->waitstate1First];
        } else if (address >= 0x8000000) {
            cycles += firstAccessCycles[waitStateControl->waitstate0First];
        }
    }
    previousAddress = address;
}

void rawWrite16(uint8_t* arr, uint32_t addr, uint16_t val)
{
    uint8_t* place = &arr[addr];
    auto asU16 = reinterpret_cast<uint16_t*>(place);
    *asU16 = val;
}

void rawWrite32(uint8_t* arr, uint32_t addr, uint32_t val)
{
    uint8_t* place = &arr[addr];
    auto asU32 = reinterpret_cast<uint32_t*>(place);
    *asU32 = val;
}

uint8_t rawLoad8(uint8_t* arr, uint32_t addr)
{ return arr[addr]; }

uint16_t rawLoad16(uint8_t* arr, uint32_t addr)
{
    uint8_t* place = &arr[addr];
    auto asU16 = reinterpret_cast<uint16_t*>(place);
    return *asU16;
}

uint32_t rawLoad32(uint8_t* arr, uint32_t addr)
{
    uint8_t* place = &arr[addr];
    auto asU32 = reinterpret_cast<uint32_t*>(place);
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

template<typename T, typename res>
bool specialReads(uint32_t addr, res& result, T func)
{
    if (addr >= 0x2040000 && addr <= 0x2FFFFFF) {
        // result = func(addr - 0x40000, true);
        // return true;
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
                   uint32_t size)
{
    if (destination.mask == EPaletteRAM) {
        vram.m_observer.setAll();
        paletteram.m_accessed = 1;
        paletteram.m_accessedPaletteColour.set();
    }

    if (destination.mask == EVRAM || source.mask == EOAM) {
        vram.m_observer.setAll();
    }

    uint32_t destination_clamped =
        clampAddress(destination.mask, destination.alignedMasked32b());
    uint32_t source_clamped =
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

void writeToAddress(uint32_t address, uint8_t value)
{
    MemoryAddress memDecoder{address};
    // iwram.write8(memDecoder, value);
    // return;
    calculateCycles(memDecoder.address,
                    (previousAddress + 1) == memDecoder.address);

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

    if (memDecoder.mask == ESRAM_L || memDecoder.mask == ESRAM_H) {
        sram.write8(memDecoder, value);
        return;
    }

    if (memDecoder.mask == EIoRAM &&
        memDecoder.address > memsizes[memDecoder.mask]) {
        return;
    }

    else if ((memDecoder.mask == EPaletteRAM || memDecoder.mask == EVRAM ||
              memDecoder.mask == EOAM) &&
             (displayCtrl->forceBlank || InterruptFlagRegister->vBlank ||
              InterruptFlagRegister->hBlank)) {
        return;
    }

    else if (memDecoder.mask == ESystemROM_L) {
        return;
    }

    else if (memDecoder.mask >= EGamePak1 && memDecoder.mask <= EGamePak6) {
        return;
    }
    address = clampAddress(memDecoder.mask, memDecoder.address);

    if (memDecoder.mask == EOAM ||
        (displayCtrl->bgMode == 7 && memDecoder.mask == EVRAM &&
         address >= 0x10000) ||
        (displayCtrl->bgMode == 4 && memDecoder.mask == EVRAM &&
         address >= 0x10000)) {
        return;
    }

    if ((displayCtrl->bgMode == 4 && memDecoder.mask == EVRAM &&
         address < 0x10000) ||
        memDecoder.mask == EPaletteRAM) {
        memoryLayout[memDecoder.mask][address] = value;
        memoryLayout[memDecoder.mask][address + 1] = value;
        return;
    }

    if (specialWrites(memDecoder.mask, address, value)) {
        return;
    }

    memoryLayout[memDecoder.mask][address] = value;
}

void writeToAddress16(uint32_t address, uint16_t value)
{
    calculateCycles(address, (previousAddress + 2) == address);
    MemoryAddress memDecoder{address};
    uint32_t mask = memDecoder.mask;
    address &= ~0xFF000000;
    uint32_t misalignment = address & 1;
    // iwram.write16(memDecoder, value);
    // return;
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

    if (mask == ESRAM_L || mask == ESRAM_H) {
        sram.write16(memDecoder, value);
        return;
    }

    if (mask == EIoRAM && address > memsizes[mask]) {
        return;
    } else if (mask == ESystemROM_L) {
        return;
    } else if (mask >= EGamePak1 && mask <= EGamePak6) {
        return;
    }

    address = clampAddress(mask, address);

    if (specialWrites(mask, address, value)) {
        return;
    }

    uint8_t* place = &memoryLayout[mask][address - misalignment];
    auto asU16 = reinterpret_cast<uint16_t*>(place);
    *asU16 = value;
}

void writeToAddress32(uint32_t address, uint32_t value)
{
    calculateCycles(address, (previousAddress + 4) == address);
    calculateCycles(address, true);
    cycles += 1;
    MemoryAddress memDecoder{address};
    uint32_t mask = memDecoder.mask;
    address &= ~0xFF000000;
    uint32_t misalignment = address & 3;
    // iwram.write32(memDecoder, value);
    // return;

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

    if (mask == ESRAM_L || mask == ESRAM_H) {
        sram.write32(memDecoder, value);
        return;
    }

    if (mask == EIoRAM && address > memsizes[mask]) {
        return;
    }

    else if (mask == ESystemROM_L) {
        return;
    }

    else if (mask >= EGamePak1 && mask <= EGamePak6) {
        return;
    }

    address = clampAddress(mask, address);

    if (specialWrites(mask, address, value)) {
        return;
    }

    uint8_t* place = &(memoryLayout[mask][address - misalignment]);
    auto asU32 = reinterpret_cast<uint32_t*>(place);
    *asU32 = value;
}

uint8_t loadFromAddress(uint32_t address, bool free)
{
    if (!free) {
        calculateCycles(address, (previousAddress + 1) == address);
    }

    MemoryAddress memDecoder{address};
    uint32_t mask = memDecoder.mask;
    // return iwram.read8(memDecoder);

    if (memDecoder.mask == ESystemROM_L || memDecoder.mask == ESystemROM_H) {
        return systemROM.read8(r, memDecoder);
    }

    if (memDecoder.mask == EExternalWorkRAM) {
        return ewram.read8(memDecoder);
    }

    if (memDecoder.mask == EInternalWorkRAM) {
        return iwram.read8(memDecoder);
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

    if (mask == ESRAM_L || mask == ESRAM_H) {
        return sram.read8(memDecoder);
    }

    address &= ~0xFF000000;

    if (mask > ESRAM_H) {
        return 0;
    }

    if (mask == EIoRAM && address > memsizes[mask]) {
        return 0;
    }

    address = clampAddress(mask, address);

    return memoryLayout[mask][address];
}

uint32_t loadFromAddress16(uint32_t address, bool free)
{
    if (!free) {
        calculateCycles(address, (previousAddress + 2) == address);
    }

    uint32_t misalignment = address & 1;

    MemoryAddress memDecoder{address};
    uint32_t mask = memDecoder.mask;
    address &= ~0xFF000000;
    // return iwram.read16(memDecoder);

    if (memDecoder.mask == ESystemROM_L || memDecoder.mask == ESystemROM_H) {
        return systemROM.read16(r, memDecoder);
    }

    if (memDecoder.mask == EExternalWorkRAM) {
        return ewram.read16(memDecoder);
    }
    if (memDecoder.mask == EInternalWorkRAM) {
        return iwram.read16(memDecoder);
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

    if (mask == ESRAM_L || mask == ESRAM_H) {
        return sram.read16(memDecoder);
    }

    if (mask == EIoRAM && address > memsizes[mask]) {
        return 0;
    }

    if (mask > ESRAM_H) {
        return 0;
    }

    address = clampAddress(mask, address);
    uint16_t tmpResult = rawLoad16(memoryLayout[mask], address - misalignment);

    return tmpResult;
}

uint32_t loadFromAddress32(uint32_t address, bool free)
{
    if (!free) {
        calculateCycles(address, (previousAddress + 4) == address);
        calculateCycles(address, true);
        cycles += 1;
    }

    uint32_t misalignment = address & 3;

    MemoryAddress memDecoder{address};
    uint32_t mask = memDecoder.mask;
    // return iwram.read32(r, memDecoder);

    if (memDecoder.mask == ESystemROM_L || memDecoder.mask == ESystemROM_H) {
        return systemROM.read32(r, memDecoder);
    }

    if (memDecoder.mask == EExternalWorkRAM) {
        return ewram.read32(r, memDecoder);
    }

    if (memDecoder.mask == EInternalWorkRAM) {
        return iwram.read32(r, memDecoder);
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

    if (mask == ESRAM_L || mask == ESRAM_H) {
        return sram.read32(r, memDecoder);
    }

    address &= ~0xFF000000;

    if (mask == EIoRAM && address > memsizes[mask]) {
        return 0;
    }

    if (mask > ESRAM_H) {
        return 0;
    }
    address = clampAddress(mask, address);

    uint32_t result = 0;

    if (r[15] < 0x4000) {
        result = rawLoad32(memoryLayout[mask], address - misalignment);
    } else {
        result = rawLoad32(memoryLayout[mask], address - misalignment);
    }

    return result;
}

void PUSH(int value)
{
    r[SP] -= 4;
    writeToAddress32(r[SP], value);
}

unsigned __int32 POP()
{

    int value = loadFromAddress32(r[SP]);
    r[SP] += 4;
    return value;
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
