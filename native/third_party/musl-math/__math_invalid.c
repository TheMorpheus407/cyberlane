#include "libm.h"

double cl_musl___math_invalid(double x)
{
	return (x - x) / (x - x);
}
