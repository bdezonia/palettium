#ifndef PAL_DOS_TEST_CONIO_H
#define PAL_DOS_TEST_CONIO_H
int inp(unsigned port);
int outp(unsigned port, int value);
unsigned inpw(unsigned port);
unsigned outpw(unsigned port, unsigned value);
int getch(void);
#endif
