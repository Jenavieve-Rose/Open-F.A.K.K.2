# Images: FTX and TGA

**Source:** FTX is Ritual's raw texture, `ftx_t` in the tool header `utils/common/qfiles.h`. TGA is the Truevision TGA 2.0 specification, read as Quake III's `R_LoadTGA` did.

**FTX layout.** `width`, `height`, `has_alpha` as little-endian 32-bit ints (12 bytes), then `width × height` RGBA texels, top row first. Some files carry extra bytes after the base level (unused mip data); only the base level is read.

**TGA layout.** An 18-byte header (id length, colour-map type, image type, colour map, origin, size, depth, descriptor), the id, then pixels. Types 2 and 10 (truecolour, RLE truecolour; 24 or 32 bits) and 3 and 11 (greyscale) decode; descriptor bit 0x20 means top row first and 0x10 right to left. Colour-mapped images are refused.

**Checks.** Width and height in 1..4096 (`kFtxMaxDimension`); the file holds the whole base level; an RLE packet may not run past the image or the file.

**Retail data.** 3,303 FTX (964 with alpha) and 22 TGA decode, with dimensions and alpha flags matching their headers.
