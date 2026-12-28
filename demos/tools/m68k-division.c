/* Division helpers for 68000 when the cross-compiler runtime targets 68020. */
static unsigned int divide(unsigned int value, unsigned int divisor, unsigned int *remainder)
{
    unsigned int quotient = 0, rest = 0;
    for (unsigned int bits = 32; bits; --bits) {
        unsigned int carry = rest >> 31;
        rest = (rest << 1) | (value >> 31);
        value <<= 1;
        quotient <<= 1;
        if (carry || rest >= divisor) {
            rest -= divisor;
            quotient |= 1;
        }
    }
    *remainder = rest;
    return quotient;
}

static unsigned int magnitude(int value)
{
    return value < 0 ? 0u - (unsigned int)value : (unsigned int)value;
}

unsigned int __udivsi3(unsigned int value, unsigned int divisor)
{
    unsigned int remainder;
    return divide(value, divisor, &remainder);
}

unsigned int __umodsi3(unsigned int value, unsigned int divisor)
{
    unsigned int remainder;
    divide(value, divisor, &remainder);
    return remainder;
}

int __divsi3(int value, int divisor)
{
    unsigned int remainder;
    unsigned int quotient = divide(magnitude(value), magnitude(divisor), &remainder);
    return (value < 0) != (divisor < 0) ? (int)(0u - quotient) : (int)quotient;
}

int __modsi3(int value, int divisor)
{
    unsigned int remainder;
    divide(magnitude(value), magnitude(divisor), &remainder);
    return value < 0 ? (int)(0u - remainder) : (int)remainder;
}
