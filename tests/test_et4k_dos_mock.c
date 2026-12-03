/* Host-only DOS service mock. Links the actual ET4KTEST entry point.
 * Models register snapshots and a banked aperture, NOT real scanout. */
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include "conio.h"
#include "dos.h"
static unsigned mode=3u, bank, seq, gc, crtc;
static unsigned key_index;
static unsigned char vram[1048576UL], rom[32768UL];
int int86(int number, union REGS *in, union REGS *out)
{
    assert(number==0x10);
    if (in->h.ah==0x0f) out->h.al=(unsigned char)mode;
    else {
        assert(in->h.ah==0);
        if (in->h.al==3 && key_index) assert(key_index==9u);
        if (in->h.al==3 || !getenv("PAL_MODE_REFUSE")) mode=in->h.al;
    }
    return 0;
}
int inp(unsigned port)
{
    switch (port) {
    case 0x3cc: return 1;
    case 0x3c4: return seq;
    case 0x3ce: return gc;
    case 0x3d4: return crtc;
    case 0x3c5: return seq==4 ? 8 : 0;
    case 0x3cf: return gc==5 ? 0x40 : gc==6 ? 4 : 0;
    case 0x3d5: return crtc==0x13 ? 100 : 0;
    case 0x3cd: return bank;
    default: assert(0); return 0;
    }
}
int outp(unsigned port, int value)
{
    switch (port) {
    case 0x3c4: seq=(unsigned)value; break;
    case 0x3ce: gc=(unsigned)value; break;
    case 0x3d4: crtc=(unsigned)value; break;
    case 0x3cd: bank=(unsigned)value; break;
    case 0x3c8: case 0x3c9: break;
    default: assert(0);
    }
    return value;
}
/* The host-only generated copy marks read versus write before MK_FP
 * so independent ET4000 bank nibbles are modeled correctly. */
static unsigned selected_bank;
void *mock_dos_fp(unsigned seg, unsigned offset)
{
    if (seg==0xc000u) return rom+offset;
    assert(seg==0xa000u && mode!=3u && offset<65536UL);
    return vram+(getenv("PAL_ALIAS") ? 0UL : (unsigned long)selected_bank*65536UL)+offset;
}
void mock_dos_select(int reading)
{
    selected_bank=reading ? bank>>4 : bank&15;
}
int getch(void)
{
    static const int keys[]={27,13,32,0,'Q',0xe0,'q','x','q'};
    FILE *f;
    char line[160];
    int found=0;
    assert(mode!=3 && key_index<sizeof(keys)/sizeof(keys[0]));
    if (!key_index) {
        f=fopen("ET4KTEST.TXT","r");
        assert(f);
        while (fgets(line,sizeof(line),f))
            if (line[0]=='W') {
                if (line[1]=='a') found=1;
            }
        fclose(f);
        assert(found);
    }
    if (key_index==8u && getenv("PAL_UPPER_Q")) {
        ++key_index;
        return 'Q';
    }
    return keys[key_index++];
}
