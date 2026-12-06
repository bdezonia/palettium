#ifndef RGFX_H
#define RGFX_H
/* Palettium unified raw-pixel API. C89 / Win16 compatible.
 * Pixel values are raw framebuffer bits; palette interpretation is separate.
 * 32-bit byte offsets; OS adapters own segmented VRAM access.
 */
typedef unsigned char rg_u8;
typedef unsigned long rg_offset;
typedef unsigned long rg_pixel;

typedef enum RG_PixelFormat {
    RG_FMT_INDEX1 = 1, RG_FMT_INDEX2, RG_FMT_INDEX4, RG_FMT_INDEX8,
    RG_FMT_INDEX16,
    RG_FMT_RGB555, RG_FMT_RGB565, RG_FMT_RGB888,
    RG_FMT_XRGB8888, RG_FMT_ARGB8888
} RG_PixelFormat;

struct RG_Device;
typedef rg_u8 (*RG_ReadByteFn)(void *, rg_offset);
typedef void (*RG_WriteByteFn)(void *, rg_offset, rg_u8);
/* Optional atomic-in-the-renderer masked logical byte update. Bits
 * outside mask are preserved by the storage provider. No readback
 * is required from the caller; ordinary byte providers still work. */
typedef void (*RG_WriteMaskedByteFn)(void *,rg_offset,rg_u8,rg_u8);
/* Optional synchronous contiguous transfers, 1..65535 bytes. The caller
 * validates logical bounds. Providers split at bank/selector boundaries.
 * Buffer belongs to caller; no retention, no access outside count. */
typedef void (*RG_ReadBlockFn)(void *, rg_offset, rg_u8 *, unsigned);
typedef void (*RG_WriteBlockFn)(void *, rg_offset, const rg_u8 *, unsigned);
/* Optional native bit-plane rows, MSB first, plane 0 = low color bit.
 * Both callbacks must be installed together. Caller clips to real pixels
 * and preserves unused bits in the final byte. No plane padding access. */
typedef void (*RG_ReadPlaneFn)(void *,unsigned,unsigned,unsigned,rg_u8 *,unsigned);
typedef void (*RG_WritePlaneFn)(void *,unsigned,unsigned,unsigned,const rg_u8 *,unsigned);
typedef struct RG_VramOps {
    RG_ReadByteFn read_byte;
    RG_WriteByteFn write_byte;
} RG_VramOps;

/* Immutable format table selected at surface initialization. Raw row operations
 * receive a device (its storage context may be opaque) and a byte row offset,
 * plus a pixel index within that row. Internal callers must clip first.
 * Optional row accelerators have identical semantics to scalar access.
 * All masks describe storage bits, including RGB555/XRGB padding, preserving
 * the historical raw-pixel contract. No color conversion takes place here. */
typedef struct RG_PixelOps {
    unsigned bits_per_pixel;
    rg_pixel mask;
    rg_pixel (*get)(struct RG_Device *, rg_offset, unsigned);
    void (*put)(struct RG_Device *, rg_offset, unsigned, rg_pixel);
    void (*fill_row)(struct RG_Device *, rg_offset, unsigned, unsigned, rg_pixel);
    void (*blit_row)(struct RG_Device *, struct RG_Device *, rg_offset,
                     rg_offset, unsigned, unsigned, unsigned, int, unsigned);
} RG_PixelOps;

const RG_PixelOps *rg_pixel_ops_for_format(RG_PixelFormat);

typedef struct RG_Surface {
    rg_u8 *pixels; /* host/short buffers only; Win16 screen uses callbacks */
    unsigned width, height;
    rg_offset stride;    /* bytes per row, NOT pixels */
    rg_offset capacity;  /* bytes available from offset zero */
    RG_PixelFormat format; /* set only by rg_init / rg_init_vram */
    const RG_PixelOps *pixel_ops;
} RG_Surface;

typedef void (*RG_PixelFn)(struct RG_Device *, int, int, rg_pixel);
typedef void (*RG_LineFn)(struct RG_Device *, int, int, int, int, rg_pixel);
typedef void (*RG_FillFn)(struct RG_Device *, int, int, int, int, rg_pixel);
/* 4-bit truth table with index (source_bit<<1)|destination_bit. */
#define RG_ROP_CLEAR 0x0
#define RG_ROP_AND 0x8
#define RG_ROP_COPY 0xC
#define RG_ROP_XOR 0x6
#define RG_ROP_OR 0xE
#define RG_ROP_SET 0xF

typedef void (*RG_BlitFn)(struct RG_Device *, struct RG_Device *,
                          int, int, int, int, int, int, unsigned);
typedef struct RG_Ops {
    RG_PixelFn pixel;
    RG_LineFn line;
    RG_FillFn fill;
    RG_BlitFn blit;
} RG_Ops;
typedef struct RG_Device {
    RG_Surface surface;
    RG_Ops ops;
    void *card_data;
    RG_VramOps vram;
    void *vram_context;
    /* Opt in after initialization; byte-only providers remain compatible. */
    RG_ReadBlockFn read_block;
    RG_WriteBlockFn write_block;
    RG_WriteMaskedByteFn write_masked_byte;
    RG_ReadPlaneFn read_plane;
    RG_WritePlaneFn write_plane;
} RG_Device;

unsigned rg_pixel_bits(RG_PixelFormat format);
rg_offset rg_min_stride(RG_PixelFormat format, unsigned width);
rg_pixel rg_rgb_pack(RG_PixelFormat format, rg_u8 r, rg_u8 g, rg_u8 b, rg_u8 a);
/* Both initializers require dimensions <= INT_MAX (signed coordinates
 * and exclusive rectangle endpoints). Memory-backed initialization
 * requires an addressable entire buffer that fits size_t.
 * On Win16 screen VRAM, always use rg_init_vram with far-access callbacks.
 */
int rg_init(RG_Device *, rg_u8 *, unsigned, unsigned, rg_offset,
            rg_offset, RG_PixelFormat);
int rg_init_vram(RG_Device *, unsigned, unsigned, rg_offset,
                 rg_offset, RG_PixelFormat, RG_VramOps, void *);
rg_u8 rg_read_byte(RG_Device *, rg_offset);
void rg_write_byte(RG_Device *, rg_offset, rg_u8);
void rg_write_masked_byte(RG_Device *,rg_offset,rg_u8 value,rg_u8 mask);
/* Validate initialized storage and coordinates without reading a pixel. */
int rg_pixel_valid(RG_Device *, int, int);
int rg_get_pixel(RG_Device *, int, int, rg_pixel *);
int rg_put_pixel(RG_Device *, int, int, rg_pixel);
void rg_software_pixel(RG_Device *, int, int, rg_pixel);
void rg_software_line(RG_Device *, int, int, int, int, rg_pixel);
void rg_software_fill(RG_Device *, int, int, int, int, rg_pixel);
void rg_software_blit(RG_Device *, RG_Device *,
                      int, int, int, int, int, int, unsigned);
#endif
