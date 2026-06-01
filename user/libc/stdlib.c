int atoi(const char *str)
{
    int result = 0;
    int sign = 1;

    while (*str == ' ' || *str == '\t')
        str++;

    if (*str == '-')
    {
        sign = -1;
        str++;
    }
    else if (*str == '+')
    {
        str++;
    }

    while (*str >= '0' && *str <= '9')
    {
        result = result * 10 + (*str - '0');
        str++;
    }

    return result * sign;
}

char *itoa(int value, char *buf, int base)
{
    char *p   = buf;
    char *p1  = buf;
    char *p2;
    unsigned int uvalue;

    // Only base 2–36 are valid
    if (base < 2 || base > 36) {
        buf[0] = '\0';
        return buf;
    }

    // Handle negative numbers in base 10 only
    if (value < 0 && base == 10) {
        *p++ = '-';
        p1++;
        // Use unsigned arithmetic to avoid overflow on INT_MIN
        uvalue = (unsigned int)(-(value + 1)) + 1u;
    } else {
        uvalue = (unsigned int)value;
    }

    // Build digits in reverse order
    do {
        unsigned int rem = uvalue % (unsigned int)base;
        *p++ = (char)(rem < 10 ? '0' + rem : 'a' + rem - 10);
        uvalue /= (unsigned int)base;
    } while (uvalue > 0);

    *p = '\0';

    // Reverse the digit portion (after any '-' sign)
    p2 = p - 1;
    while (p1 < p2) {
        char tmp = *p1;
        *p1++    = *p2;
        *p2--    = tmp;
    }

    return buf;
}

char *utoa(unsigned int value, char *buf, int base)
{
    char *p  = buf;
    char *p1 = buf;
    char *p2;

    if (base < 2 || base > 36) {
        buf[0] = '\0';
        return buf;
    }

    do {
        unsigned int rem = value % (unsigned int)base;
        *p++ = (char)(rem < 10 ? '0' + rem : 'a' + rem - 10);
        value /= (unsigned int)base;
    } while (value > 0);

    *p = '\0';

    p2 = p - 1;
    while (p1 < p2) {
        char tmp = *p1;
        *p1++    = *p2;
        *p2--    = tmp;
    }

    return buf;
}