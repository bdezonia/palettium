#ifndef PAL_DOS_TEST_DOS_H
#define PAL_DOS_TEST_DOS_H
union REGS { struct { unsigned char al, ah; } h; };
int int86(int number, union REGS *in, union REGS *out);
void *mock_dos_fp(unsigned seg, unsigned offset);
#define MK_FP(s,o) mock_dos_fp((s),(o))
#define __far
#endif
