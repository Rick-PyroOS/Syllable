/*
 *  The Syllable kernel
 *  Sampling profiler: the kernel records the interrupted instruction address
 *  of a profiled process on every timer tick, and the chain of return
 *  addresses it finds by following the frame pointers on the user stack.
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
 */

#ifndef __F_SYLLABLE_SAMPLER_H__
#define __F_SYLLABLE_SAMPLER_H__

#include <atheos/types.h>

#ifdef __cplusplus
extern "C" {
#endif

/* sample_profile() operations */
enum
{
	SAMPLE_START = 1,	/* nArg = max samples (0: default); start sampling process nProc, a pid as getpid() gives it (0: the caller) */
	SAMPLE_STOP = 2,	/* stop sampling nProc now and snapshot its images (it keeps running) */
	SAMPLE_READ = 3,	/* copy a finished profile out; pBuf NULL: return the size needed */
	SAMPLE_DISCARD = 4	/* drop nProc's profile, finished or not */
};

#define SAMPLE_MAGIC		0x4c504d53	/* "SMPL" */
#define SAMPLE_VERSION		3
#define SAMPLE_DEFAULT_MAX	60000		/* one minute at 1000 Hz */
#define SAMPLE_MAX_MAX		1000000
#define SAMPLE_MAX_DEPTH	64		/* return addresses kept per sample */
#define SAMPLE_WORDS_PER_SAMPLE	24		/* the buffer: this many 32-bit words per sample asked for */
#define SAMPLE_MAX_PROFILES	8
#define SAMPLE_MAX_IMAGES	256

/* SAMPLE_READ returns: a header, the images, then sh_nSampleWords 32-bit
   words of samples: sh_nSampleCount of them, each a Sample_s and then its
   ss_nDepth return addresses */
typedef struct
{
	uint32	sh_nMagic;
	uint32	sh_nVersion;
	uint32	sh_nProcess;		/* process id */
	uint32	sh_nHz;			/* samples per second of CPU time */
	uint32	sh_nSampleCount;
	uint32	sh_nLost;		/* ticks dropped because the buffer was full */
	uint32	sh_nImageCount;		/* the process's images, then the kernel's */
	uint32	sh_nKernelImageCount;
	char	sh_zName[64];		/* process name */
	uint32	sh_nSampleWords;	/* size of the samples, in 32-bit words */
} SampleHeader_s;

typedef struct
{
	uint32	si_nTextAddress;	/* where the text area is mapped */
	uint32	si_nTextSize;
	uint32	si_nLinkAddress;	/* the address the linker gave the start of the text area */
	uint32	si_nKernel;		/* 1: a kernel image (kernel.so or a driver) */
	char	si_zPath[256];
} SampleImage_s;

typedef struct
{
	uint32	ss_nThread;		/* thread id */
	uint32	ss_nAddress;		/* interrupted instruction; below 0x80000000 = in the kernel */
	uint32	ss_nUserAddress;	/* in the kernel: where the thread entered it from user space (0: a kernel-only thread); else ss_nAddress */
	uint32	ss_nDepth;		/* return addresses that follow: the user code's callers, innermost first,
					   from its frame-pointer chain (code built without frame pointers breaks it) */
} Sample_s;

#ifndef __KERNEL__
int sample_profile( int nOp, int nProc, int nArg, void* pBuf, int nSize );
#endif

#ifdef __cplusplus
}
#endif

#endif /* __F_SYLLABLE_SAMPLER_H__ */
