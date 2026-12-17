#include "libm.h"

double cl_musl___math_uflow(uint32_t sign)
{
	return cl_musl___math_xflow(sign, 0x1p-767);
}
