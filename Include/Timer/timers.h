#pragma once
#include <cstdint>

bool timerReloadWrite(const uint32_t addr, const uint32_t val);
bool reloadCounter(const uint32_t addr, const uint32_t val);
void updateTimers(const uint64_t cycles);
