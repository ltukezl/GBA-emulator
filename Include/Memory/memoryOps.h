#pragma once

#include <array>
#include <cstdint>
#include <vector>

#include "Memory/MemoryAreas/BIOS.h"
#include "Memory/MemoryAreas/EWRAM.h"
#include "Memory/MemoryAreas/IWRAM.h"
#include "Memory/MemoryAreas/OAMRAM.h"
#include "Memory/MemoryAreas/PaletteRAM.h"
#include "Memory/MemoryAreas/SRAM.h"
#include "Memory/MemoryAreas/VRAM.h"

extern BIOS systemROM;
extern ExternalWorkRAM ewram;
extern InternalWorkRAM iwram;
extern uint8_t IoRAM[0x801];
extern PaletteRAM paletteram;
extern VRAM vram;
extern OAMRAM oamRam;
extern Sram sram;
extern std::vector<unsigned char> GamePak;
extern std::array<unsigned char*, 16> memoryLayout;

// create memory for the different memory areas

void DmaIncreasing(uint32_t dmaNumber,
                   MemoryAddress destination,
                   MemoryAddress source,
                   const uint32_t size);

void rawWrite16(uint8_t* arr, const uint32_t addr, const uint16_t val);
void rawWrite32(uint8_t* arr, const uint32_t addr, const uint32_t val);

uint8_t rawLoad8(const uint8_t* arr, const uint32_t addr);
uint16_t rawLoad16(const uint8_t* arr, const uint32_t addr);
uint32_t rawLoad32(const uint8_t* arr, const uint32_t addr);

uint8_t loadFromAddress(uint32_t addr, const bool free = false);
uint32_t loadFromAddress16(uint32_t addr, const bool free = false);
uint32_t loadFromAddress32(uint32_t addr, const bool free = false);

void writeToAddress(const uint32_t addr, const uint8_t val);
void writeToAddress16(const uint32_t addr, const uint16_t val);
void writeToAddress32(const uint32_t addr, const uint32_t val);

void memoryInits();
