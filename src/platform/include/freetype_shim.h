#ifndef FREETYPE_SHIM_H
#define FREETYPE_SHIM_H
typedef void *FT_Library;
typedef void *FT_Face;
typedef unsigned int FT_UInt;
typedef unsigned long FT_ULong;
typedef int FT_Error;
#define FT_LOAD_DEFAULT 0
static inline FT_Error FT_Init_FreeType(FT_Library *alibrary) { if (alibrary) *alibrary = (void *)1; return 0; }
static inline FT_Error FT_New_Face(FT_Library lib, const char *path, long idx, FT_Face *aface) { (void)lib; (void)path; (void)idx; if (aface) *aface = (void *)1; return 0; }
static inline void FT_Done_Face(FT_Face face) { (void)face; }
static inline void FT_Done_FreeType(FT_Library lib) { (void)lib; }
static inline FT_UInt FT_Get_Char_Index(FT_Face face, FT_ULong charcode) { (void)face; (void)charcode; return 1; }
#endif
