#ifndef PAL_DOS_TEST_DOS_H
#define PAL_DOS_TEST_DOS_H
union REGS {
    struct { unsigned char al,ah,bl,bh,cl,ch,dl,dh; } h;
    struct { unsigned short ax,bx,cx,dx,si,di; } x;
};
int int86(int number, union REGS *in, union REGS *out);
void *mock_dos_fp(unsigned seg, unsigned offset);
#define MK_FP(s,o) mock_dos_fp((s),(o))
#define __far
#endif
