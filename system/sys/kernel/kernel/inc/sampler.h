/*
 *  The Syllable kernel
 *  Sampling profiler, kernel side (sampler.c)
 *
 *  This program is free software; you can redistribute it and/or
 *  modify it under the terms of version 2 of the GNU Library
 *  General Public License as published by the Free Software
 *  Foundation.
 */

#ifndef __F_INC_SAMPLER_H__
#define __F_INC_SAMPLER_H__

#include <kernel/types.h>
#include <atheos/sampler.h>
#include <inc/scheduler.h>

/* From the timer interrupt (boot CPU), with interrupts off */
void sampler_tick( SysCallRegs_s *psRegs );

/* The last thread of psProc is exiting: finish its profile while its images
   are still loaded */
void sampler_process_exit( Process_s *psProc );

/* psProc is about to exec(): the samples so far belong to the old program */
void sampler_process_exec( Process_s *psProc );

/* elf.c: the text areas of psProc's images, or the kernel's (psProc NULL) */
int get_image_text_list( Process_s *psProc, SampleImage_s *pasList, int nMax );

int sys_sample_profile( int nOp, int nPid, int nArg, void *pBuf, int nSize );

#endif /* __F_INC_SAMPLER_H__ */
