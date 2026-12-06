/* Native TLS: each thread's TCB and static TLS blocks, the DTV and
   ___tls_get_addr for libraries loaded after exec.
   This file is part of the GNU C Library (Syllable add-on).

   The GNU C Library is free software; you can redistribute it and/or
   modify it under the terms of the GNU Lesser General Public
   License as published by the Free Software Foundation; either
   version 2.1 of the License, or (at your option) any later version.  */

/* The kernel's ELF loader does the linking: it gives every image with a
   PT_TLS segment a module id (image handle + 1), gives the program and the
   libraries loaded at exec a static offset below the thread pointer (i386
   variant II), applies the TLS relocations, and reports the layout through
   get_image_tls_info().  This file does the rest: it builds each thread's
   TCB and static blocks (see tcb.h), and allocates the blocks of libraries
   loaded later with load_library() on first use, through the thread's DTV.

   Nothing here may touch errno or call a function that does: it runs
   before the thread has a TCB, and errno may be a __thread variable.  Only
   INTERNAL_SYSCALL, memcpy/memset, and (in ___tls_get_addr and at thread
   exit, when the TCB is in place) malloc.  */

#include <errno.h>
#include <stdlib.h>
#include <string.h>
#include <malloc.h>
#include <sysdep.h>
#include <sys/syscall.h>
#include <sys/debug.h>
#include <syllable/image.h>
#include <syllable/atomic.h>
#include <tcb.h>

#define TLS_MAX_MODULES	256		/* the kernel's MAX_IMAGE_COUNT */

/* The static layout, read once by __libc_tls_init(): fixed after exec */
static int tls_mode;
static unsigned int tls_static_size;	/* bytes below the TP, rounded */
static unsigned int tls_static_align;
static unsigned int tls_alloc_size;
static int tls_static_offset[TLS_MAX_MODULES + 1];
static const void *tls_init_image[TLS_MAX_MODULES + 1];
static unsigned int tls_init_size[TLS_MAX_MODULES + 1];
static unsigned int tls_block_size[TLS_MAX_MODULES + 1];

/* Per module id, bumped when unload_library() removes the image: a block
   allocated before belongs to a library that is gone (its module id may be
   given to the next library loaded) */
static atomic_t tls_generation[TLS_MAX_MODULES + 1];

/* One DTV entry per module id, for modules without a static block */
typedef struct
{
  char *block;			/* the thread's copy; NULL until first use */
  int generation;		/* tls_generation[module] when allocated */
} dtv_entry_t;

typedef struct
{
  unsigned long int ti_module;
  unsigned long int ti_offset;
} tls_index;

static int
tls_image_info (int image, image_tls_info *info)
{
  INTERNAL_SYSCALL_DECL (err);
  int r = INTERNAL_SYSCALL (get_image_tls_info, err, 2, image, info);
  return INTERNAL_SYSCALL_ERROR_P (r, err) ? -1 : 0;
}

static int
tls_image_tree_info (int image, int sub, image_info *info)
{
  INTERNAL_SYSCALL_DECL (err);
  int r = INTERNAL_SYSCALL (get_image_info, err, 3, image, sub, info);
  return INTERNAL_SYSCALL_ERROR_P (r, err) ? -1 : 0;
}

/* Record the static TLS block of IMAGE and of every image it needs */
static void
tls_scan_image (int image, unsigned char *seen)
{
  image_tls_info ti;
  image_info ii;
  int i, n;

  if (image < 0 || image >= TLS_MAX_MODULES || seen[image])
    return;
  seen[image] = 1;

  if (tls_image_info (image, &ti) == 0)
    {
      tls_static_size = ti.ti_static_size;
      tls_static_align = ti.ti_static_align;
      if (ti.ti_module_id > 0 && ti.ti_module_id <= TLS_MAX_MODULES
	  && ti.ti_static_offset != 0)
	{
	  tls_static_offset[ti.ti_module_id] = ti.ti_static_offset;
	  tls_init_image[ti.ti_module_id] = ti.ti_init_image;
	  tls_init_size[ti.ti_module_id] = ti.ti_init_size;
	  tls_block_size[ti.ti_module_id] = ti.ti_block_size;
	}
    }

  if (tls_image_tree_info (image, -1, &ii) != 0)
    return;
  n = ii.ii_sub_image_count;
  for (i = 0; i < n; i++)
    if (tls_image_tree_info (image, i, &ii) == 0)
      tls_scan_image (ii.ii_image_id, seen);
}

/* Mark IMAGE and every image it needs in SEEN */
static void
tls_scan_tree (int image, unsigned char *seen)
{
  image_info ii;
  int i, n;

  if (image < 0 || image >= TLS_MAX_MODULES || seen[image])
    return;
  seen[image] = 1;
  if (tls_image_tree_info (image, -1, &ii) != 0)
    return;
  n = ii.ii_sub_image_count;
  for (i = 0; i < n; i++)
    if (tls_image_tree_info (image, i, &ii) == 0)
      tls_scan_tree (ii.ii_image_id, seen);
}

unsigned int
attribute_hidden
__libc_tls_init (void)
{
  unsigned char seen[TLS_MAX_MODULES];
  INTERNAL_SYSCALL_DECL (err);
  int r;

  /* Only a TLS-mode process may set a TCB.  NULL also clears anything left
     over (there is nothing at exec).  */
  r = INTERNAL_SYSCALL (set_thread_area, err, 1, NULL);
  if (INTERNAL_SYSCALL_ERROR_P (r, err))
    return 0;
  tls_mode = 1;

  memset (seen, 0, sizeof (seen));
  tls_scan_image (0, seen);	/* the program, then its libraries */

  if (tls_static_align < 16)
    tls_static_align = 16;
  tls_static_size = (tls_static_size + tls_static_align - 1)
		    & ~(tls_static_align - 1);
  tls_alloc_size = tls_static_size + TCB_SIZE + tls_static_align;
  return tls_alloc_size;
}

unsigned int
attribute_hidden
__libc_tls_alloc_size (void)
{
  return tls_alloc_size;
}

void
attribute_hidden
__libc_tls_setup (void *mem)
{
  INTERNAL_SYSCALL_DECL (err);
  char *tp, *tld;
  int m, thid;

  tp = (char *) (((unsigned long int) mem + tls_static_size
		  + tls_static_align - 1) & ~(tls_static_align - 1));

  /* The static blocks: .tdata copied, .tbss zeroed */
  memset (tp - tls_static_size, 0, tls_static_size);
  for (m = 1; m <= TLS_MAX_MODULES; m++)
    if (tls_static_offset[m] != 0)
      memcpy (tp - tls_static_offset[m], tls_init_image[m], tls_init_size[m]);

  /* The TCB: a copy of the thread's old TLD (process id, the C library's
     slots and the alloc_tld() slots keep their values and offsets), with
     the TP at 0 and 16 and the thread id moved to TCB_THID */
  __asm__ __volatile__ ("movl %%gs:%c1,%0" : "=r" (tld) : "i" (TLD_BASE));
  memcpy (tp, tld, TCB_SIZE);
  thid = *(int *) (tld + TLD_THID);
  *(char **) (tp + TCB_SELF) = tp;
  *(char **) (tp + TLD_BASE) = tp;
  *(int *) (tp + TCB_THID) = thid;
  *(int **) (tp + TLD_ERRNO_ADDR) = (int *) (tp + TLD_ERRNO);
  *(void **) (tp + TCB_DTV) = NULL;

  INTERNAL_SYSCALL (set_thread_area, err, 1, tp);

#if USE___THREAD
  /* errno is a __thread variable: point the old TLD_ERRNO_ADDR field at
     it, now that %gs reaches this thread's block */
  *(int **) (tp + TLD_ERRNO_ADDR) = &errno;
#endif
}

static inline char *
tls_tp (void)
{
  char *tp;
  __asm__ ("movl %%gs:0,%0" : "=r" (tp));
  return tp;
}

static void __attribute__ ((noreturn))
tls_fatal (const char *what, unsigned long int module)
{
  dbprintf ("libc: ___tls_get_addr: %s (TLS module %lu)\n", what, module);
  abort ();
}

/* A module without a static block: the thread's own copy, allocated on
   first use */
static void *
tls_get_addr_dynamic (tls_index *ti)
{
  unsigned long int m = ti->ti_module;
  dtv_entry_t *dtv, *e;
  image_tls_info info;
  int gen;

  if (!tls_mode || !__tcb_active ())
    tls_fatal ("no TCB in this thread", m);
  if (m == 0 || m > TLS_MAX_MODULES)
    tls_fatal ("bad module id", m);

  __asm__ ("movl %%gs:%c1,%0" : "=r" (dtv) : "i" (TCB_DTV));
  if (dtv == NULL)
    {
      dtv = calloc (TLS_MAX_MODULES + 1, sizeof (dtv_entry_t));
      if (dtv == NULL)
	tls_fatal ("out of memory for the DTV", m);
      __asm__ __volatile__ ("movl %0,%%gs:%c1" : : "r" (dtv), "i" (TCB_DTV));
    }
  e = &dtv[m];
  gen = atomic_read (&tls_generation[m]);

  if (e->block != NULL && e->generation != gen)
    {
      /* The library was unloaded since: start again from its template */
      free (e->block);
      e->block = NULL;
    }

  if (e->block == NULL)
    {
      unsigned int align;

      if (tls_image_info (m - 1, &info) != 0 || info.ti_module_id != (int) m)
	tls_fatal ("no such module", m);
      align = info.ti_align < sizeof (void *) ? sizeof (void *) : info.ti_align;
      e->block = memalign (align, info.ti_block_size ? info.ti_block_size : 1);
      if (e->block == NULL)
	tls_fatal ("out of memory for a TLS block", m);
      memcpy (e->block, info.ti_init_image, info.ti_init_size);
      memset (e->block + info.ti_init_size, 0,
	      info.ti_block_size - info.ti_init_size);
      e->generation = gen;
    }
  return e->block + ti->ti_offset;
}

/* The general and local dynamic models (GNU i386 ABI): ___tls_get_addr
   takes the tls_index in %eax, __tls_get_addr on the stack */
void *
__attribute__ ((regparm (1)))
___tls_get_addr (tls_index *ti)
{
  unsigned long int m = ti->ti_module;

  if (m <= TLS_MAX_MODULES && tls_static_offset[m] != 0)
    return tls_tp () - tls_static_offset[m] + ti->ti_offset;
  return tls_get_addr_dynamic (ti);
}

void *
__tls_get_addr (tls_index *ti)
{
  return ___tls_get_addr (ti);
}

void
attribute_hidden
__libc_tls_thread_free (void)
{
  dtv_entry_t *dtv;
  int m;

  if (!tls_mode || !__tcb_active ())
    return;
  __asm__ ("movl %%gs:%c1,%0" : "=r" (dtv) : "i" (TCB_DTV));
  if (dtv == NULL)
    return;
  __asm__ __volatile__ ("movl %0,%%gs:%c1" : : "r" (0), "i" (TCB_DTV));
  for (m = 1; m <= TLS_MAX_MODULES; m++)
    free (dtv[m].block);
  free (dtv);
}

/* unload_library() of LIB may remove it and the libraries it needs:
   remember them (TREE: TLS_MAX_MODULES flags, by image handle) ... */
void
attribute_hidden
__libc_tls_unload_begin (int lib, unsigned char *tree)
{
  memset (tree, 0, TLS_MAX_MODULES);
  if (tls_mode)
    tls_scan_tree (lib, tree);
}

/* ... and after it, the ones that are gone get a new generation, so each
   thread's next ___tls_get_addr for that module id starts afresh */
void
attribute_hidden
__libc_tls_unload_end (unsigned char *tree)
{
  image_tls_info info;
  int i;

  if (!tls_mode)
    return;
  for (i = 0; i < TLS_MAX_MODULES; i++)
    if (tree[i] && tls_image_info (i, &info) != 0)
      atomic_add (&tls_generation[i + 1], 1);
}
