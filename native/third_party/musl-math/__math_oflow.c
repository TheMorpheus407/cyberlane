#include "libm.h"

double cl_musl___math_oflow(uint32_t sign)
{
	return cl_musl___math_xflow(sign, 0x1p769);
}
