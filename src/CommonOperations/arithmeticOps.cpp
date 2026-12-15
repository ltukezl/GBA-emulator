#include <cstdint>

#include "GBAcpu.h"

void negative(const int result)
{
    r.m_cpsr.negative = result < 0;
}

void zero(const int result)
{
    r.m_cpsr.zero = result == 0;
}

void addCarry(const int operand1, const int operand2, const int result)
{
    const auto a = static_cast<uint64_t>(static_cast<uint32_t>(operand1));
    const auto b = static_cast<uint64_t>(static_cast<uint32_t>(operand2));
    const auto c = a + b + result;

    r.m_cpsr.carry = (c >> 32) & 1;
}

void addOverflow(const int operand1, const int operand2, const int result)
{
    r.m_cpsr.overflow =
        ((operand1 & operand2 & ~result) | (~operand1 & ~operand2 & result)) >>
            31 &
        1;
}

void subCarry(const int operand1, const int operand2, const int result)
{
    r.m_cpsr.carry = ((operand1 & ~operand2) | (operand1 & ~result) |
                      (~operand2 & ~result)) >>
            31 &
        1;
}

void subOverflow(const int operand1, const int operand2, const int result)
{
    r.m_cpsr.overflow =
        ((~operand1 & operand2 & result) | (operand1 & ~operand2 & ~result)) >>
            31 &
        1;
}

void Sub(int& saveTo, int operand1, int operand2)
{
    saveTo = operand1 - operand2;
}

void Subs(int& saveTo, int operand1, int operand2)
{
    saveTo = operand1 - operand2;
    zero(saveTo);
    negative(saveTo);
    subCarry(operand1, operand2, saveTo);
    subOverflow(operand1, operand2, saveTo);
}

void Add(int& saveTo, int operand1, int operand2)
{
    saveTo = operand1 + operand2;
}

void Adds(int& saveTo, int operand1, int operand2)
{
    saveTo = operand1 + operand2;
    zero(saveTo);
    negative(saveTo);
    addCarry(operand2, operand1, saveTo);
    addOverflow(operand2, operand1, saveTo);
}

void Rsb(int& saveTo, int operand1, int operand2)
{
    saveTo = operand2 - operand1;
}

void Rsbs(int& saveTo, int operand1, int operand2)
{
    saveTo = operand2 - operand1;
    zero(saveTo);
    negative(saveTo);
    subCarry(operand2, operand1, saveTo);
    subOverflow(operand2, operand1, saveTo);
}

void Adc(int& saveTo, int operand1, int operand2)
{
    saveTo = operand1 + operand2 + r.m_cpsr.carry;
}

void Adcs(int& saveTo, int operand1, int operand2)
{
    saveTo = operand1 + operand2 + r.m_cpsr.carry;
    zero(saveTo);
    negative(saveTo);
    addCarry(operand2, operand1, r.m_cpsr.carry);
    addOverflow(operand2, operand1, saveTo);
}

void Sbc(int& saveTo, int operand1, int operand2)
{
    saveTo = operand1 - operand2 - !r.m_cpsr.carry;
}

void Sbcs(int& saveTo, int operand1, int operand2)
{
    saveTo = operand1 - operand2 - !r.m_cpsr.carry;
    zero(saveTo);
    negative(saveTo);
    subCarry(operand1, operand2, saveTo);
    subOverflow(operand1, operand2, saveTo);
}

void Rsc(int& saveTo, int operand1, int operand2)
{
    saveTo = operand2 - operand1 - !r.m_cpsr.carry;
}

void Rscs(int& saveTo, int operand1, int operand2)
{
    saveTo = operand2 - operand1 - !r.m_cpsr.carry;
    zero(saveTo);
    negative(saveTo);
    subCarry(operand2, operand1, saveTo);
    subOverflow(operand2, operand1, saveTo);
}

void Neg(int& saveTo, int operand1, int operand2)
{
    Rsbs(saveTo, operand2, 0);
}
