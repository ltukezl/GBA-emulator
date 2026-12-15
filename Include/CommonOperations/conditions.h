#ifndef CONDITIONS_H
#define CONDITIONS_H

#include <string>

class Registers;

int BEQ(const Registers& reg);
int BNE(const Registers& reg);
int BCS(const Registers& reg);
int BCC(const Registers& reg);
int BMI(const Registers& reg);
int BPL(const Registers& reg);
int BVS(const Registers& reg);
int BVC(const Registers& reg);
int BHI(const Registers& reg);
int BLS(const Registers& reg);
int BLT(const Registers& reg);
int BGE(const Registers& reg);
int BGT(const Registers& reg);
int BLE(const Registers& reg);
int noCond(const Registers& reg);

extern int (*conditions[16])(const Registers& reg);
extern std::string conditions_s[16];

#endif
