#ifndef ARITHMETICOPS_H
#define ARITHMETICOPS_H

void negative(const int result);

void zero(const int result);

void addCarry(const int operand1, const int operand2, const int result);

void addOverflow(const int operand1, const int operand2, const int result);

void subCarry(const int operand1, const int operand2, const int result);

void subOverflow(const int operand1, const int operand2, const int result);

void Sub(int& saveTo, int operand1, int operand2);

void Subs(int& saveTo, int operand1, int operand2);

void Add(int& saveTo, int operand1, int operand2);

void Adds(int& saveTo, int operand1, int operand2);

void Rsb(int& saveTo, int operand1, int operand2);

void Rsbs(int& saveTo, int operand1, int operand2);

void Adc(int& saveTo, int operand1, int operand2);

void Adcs(int& saveTo, int operand1, int operand2);

void Sbc(int& saveTo, int operand1, int operand2);

void Sbcs(int& saveTo, int operand1, int operand2);

void Rsc(int& saveTo, int operand1, int operand2);

void Rscs(int& saveTo, int operand1, int operand2);

void Neg(int& saveTo, int operand1, int operand2);

#endif
