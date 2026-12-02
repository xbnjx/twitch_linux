#ifndef JPEGLIB_SHIM_H
#define JPEGLIB_SHIM_H
#include <stddef.h>
typedef int boolean;
#define TRUE 1
#define FALSE 0
#define JPEG_HEADER_OK 1
#define JCS_RGB 2
struct jpeg_decompress_struct;
typedef struct jpeg_decompress_struct *j_common_ptr;
struct jpeg_error_mgr {
    int msg_code;
    void (*error_exit)(j_common_ptr cinfo);
};
struct jpeg_decompress_struct {
    struct jpeg_error_mgr *err;
    unsigned int image_width;
    unsigned int image_height;
    unsigned int output_width;
    unsigned int output_height;
    unsigned int output_scanline;
    int out_color_space;
    int output_components;
    unsigned int scale_num;
    unsigned int scale_denom;
};
#define jpeg_std_error(err) (err)
#define jpeg_create_decompress(cinfo) ((void)(cinfo))
#define jpeg_mem_src(cinfo, buf, len) ((void)(cinfo), (void)(buf), (void)(len))
#define jpeg_read_header(cinfo, req) (0)
#define jpeg_start_decompress(cinfo) (0)
#define jpeg_read_scanlines(cinfo, rows, n) (0)
#define jpeg_finish_decompress(cinfo) (1)
#define jpeg_abort_decompress(cinfo) ((void)(cinfo))
#define jpeg_destroy_decompress(cinfo) ((void)(cinfo))
#endif
