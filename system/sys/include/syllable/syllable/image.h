/*
 *  The AtheOS kernel
 *  Copyright (C) 1999 - 2000 Kurt Skauen
 *
 *  This program is free software; you can redistribute it and/or
 *  modify it under the terms of version 2 of the GNU Library
 *  General Public License as published by the Free Software
 *  Foundation.
 *
 *  This program is distributed in the hope that it will be useful,
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 *  GNU General Public License for more details.
 *
 *  You should have received a copy of the GNU General Public License
 *  along with this program; if not, write to the Free Software
 *  Foundation, Inc., 59 Temple Place, Suite 330, Boston, MA  02111-1307  USA
 */

#ifndef	__F_ATHEOS_IMAGE_H__
#define	__F_ATHEOS_IMAGE_H__

#ifdef __cplusplus
extern "C" {
#endif

#include <atheos/types.h>

typedef int image_entry( char** argv, char** envv );
typedef int image_init( int nImageID );
typedef void image_term( int nImageID );

typedef struct
{
    int		 ii_image_id;			/* image id. */
    int		 ii_type;				/* image type (IM_APP_SPACE, IM_ADDON_SPACE or IM_LIBRARY_SPACE). */
    int		 ii_open_count;			/* open count private to the owner process. */
    int		 ii_sub_image_count;	/* number of dll's linked to this image. */
    int		 ii_init_order;			/* the larger the later to be initiated. */
    image_entry* ii_entry_point;	/* entry point (_start()) */
    image_init*	 ii_init;			/* init routine. (global contructors) */
    image_term*	 ii_fini;			/* terminate routine. (global destructors) */
    dev_t	 ii_device;				/* device number for file. */
    int		 ii_inode;				/* inode number for file. */
    char	 ii_name[ 256 ];  		/* full pathname of image. */
    void*	 ii_text_addr;			/* address of text segment. */
    void*	 ii_data_addr;			/* address of data segment. */
    int		 ii_text_size;			/* size of text segment. */
    int		 ii_data_size;			/* size of data segment (including BSS). */
} image_info;

/* Thread-local storage layout of one image, from get_image_tls_info().  The
   kernel only lays out the blocks (i386 TLS variant II: the static blocks lie
   below the thread pointer); the C library allocates them for each thread,
   copies the initialisation image in, and calls set_thread_area(). */
typedef struct
{
    int		 ti_module_id;			/* TLS module id (DTPMOD32 value), 0 if the image has no PT_TLS. */
    int		 ti_static_offset;		/* block starts at TP - ti_static_offset, 0 if not in static TLS (loaded after exec). */
    void*	 ti_init_image;			/* address of the initialisation image (.tdata). */
    uint32	 ti_init_size;			/* bytes to copy from ti_init_image; the rest of the block is zeroed. */
    uint32	 ti_block_size;			/* size of the TLS block (.tdata + .tbss). */
    uint32	 ti_align;				/* alignment of the TLS block. */
    uint32	 ti_static_size;		/* whole process: bytes of static TLS below the TP. */
    uint32	 ti_static_align;		/* whole process: alignment the TP must have. */
    uint32	 ti_reserved[4];
} image_tls_info;

enum
{
    IM_KERNEL_SPACE,
    IM_APP_SPACE,
    IM_ADDON_SPACE,
    IM_LIBRARY_SPACE,
};

int load_library( const char* pzPath, uint32 nFlags );
int unload_library( int nLibrary );

int get_image_id( void );
#ifndef __KERNEL__
int get_image_info( int nImage, int nSubImage, image_info* psInfo );
#endif

int get_library_info( int nLibrary, image_info* psInfo );
#ifndef __KERNEL__
int get_image_tls_info( int nImage, image_tls_info* psInfo );
#endif
int get_symbol_address( int nLibrary, const char* pzName, int nIndex, void** pPtr );
int find_module_by_address( const void* pAddress );

#ifdef __cplusplus
}
#endif

#endif	/* __F_ATHEOS_IMAGE_H__ */
