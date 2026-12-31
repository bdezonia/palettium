/* SPDX-License-Identifier: Apache-2.0 */
static void sample(PAL_VddTextFrame *out)
{
    static const unsigned char letters[4][7]={
        {30,17,17,30,16,16,16},{14,17,17,31,17,17,17},
        {16,16,16,16,16,16,31},{31,4,4,4,4,4,4}};
    static const char label[]="PALETTIUM";
    static const unsigned char extra[4][7]={
        {31,16,16,30,16,16,31},{14,4,4,4,4,4,14},
        {17,17,17,17,17,17,14},{17,27,21,21,17,17,17}};
    unsigned i,j;
    out->pel_mask=255; out->planes=15; out->mode=8;
    memset(out->glyph[219],255,16);
    for(i=0;i<16;++i) {
        out->palette[i]=(unsigned char)i;
        for(j=0;j<3;++j)
            out->dac[i][j]=(unsigned char)(((i&(4u>>j))?42:0)+(i>=8?21:0));
        if(i==6) out->dac[i][1]=21;
        for(j=0;j<4;++j) {
            out->cells[2*(3*80+6+4*i+j)]=219;
            out->cells[2*(3*80+6+4*i+j)+1]=(unsigned char)i;
        }
    }
    for(i=0;i<8;++i)
        for(j=0;j<14;++j)
            out->glyph[(unsigned)"PALTEIUM"[i]][j+1]=(unsigned char)
                ((i<4?letters[i][j/2]:extra[i-4][j/2])<<2);
    for(i=0;i<9;++i) {
        out->cells[2*(7*80+33+i)]=(unsigned char)label[i];
        out->cells[2*(7*80+33+i)+1]=0x1f;
        out->cells[2*(10*80+33+i)]=(unsigned char)label[i];
        out->cells[2*(10*80+33+i)+1]=0x8e;
    }
    i=7*80+42;
    out->cells[2*i+1]=15;
    out->cursor[0]=13; out->cursor[1]=15;
    out->cursor[2]=(unsigned char)(i>>8); out->cursor[3]=(unsigned char)i;
}
