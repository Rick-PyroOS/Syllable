/*
 *  The Syllable kernel
 *  Sampling profiler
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

/*
 * On every timer tick (1000 Hz, boot CPU) the thread that was running is
 * checked against a small table of profiled processes; if it belongs to one,
 * the interrupted instruction address (user or kernel), the thread id and the
 * user code's call chain go into that profile's buffer.  The call chain is
 * the return addresses found by following the saved frame pointers (ebp) up
 * the user stack, reading only words whose page is present and user-readable
 * (the tick can't take a page fault), and stopping at a frame that doesn't
 * lie above the last one.  Code built without frame pointers breaks the
 * chain: the caller of such a function is missed, or the walk ends there.  When the process exits (or SAMPLE_STOP is
 * called) the profile takes a snapshot of the process's images and the
 * kernel's: where each text area is mapped, the address the linker gave it,
 * and its path.  The `sample` tool reads it all with SAMPLE_READ and writes a
 * file that `sb profile samples` turns into per-object gmon.out files and a
 * flat profile across the program and every library it loaded.
 *
 * Unlike gprof, nothing has to be rebuilt, and time in shared libraries and in
 * the kernel is seen.  Limits: boot CPU only (like ITIMER_PROF); an image
 * unloaded before the snapshot is not in it, so its samples stay unresolved;
 * kernel code's own callers are not walked (a kernel sample's chain starts
 * at the user code that entered the kernel).
 */

#include <kernel/types.h>
#include <kernel/areas.h>
#include <kernel/spinlock.h>
#include <kernel/malloc.h>
#include <kernel/kdebug.h>
#include <kernel/string.h>
#include <kernel/threads.h>
#include <kernel/time.h>
#include <posix/errno.h>
#include <macros.h>
#include <inc/scheduler.h>
#include <inc/areas.h>
#include <inc/sampler.h>

enum
{
	SP_FREE = 0,
	SP_RUNNING,	/* the tick adds samples */
	SP_FINISHING,	/* taking the image snapshot */
	SP_DONE,	/* waiting for SAMPLE_READ */
	SP_READING	/* being copied out */
};

typedef struct
{
	int sp_nState;
	proc_id sp_hProc;		/* the kernel's process handle (tc_hProcID) */
	int sp_nPid;			/* the pid userland knows: the main thread's id */
	area_id sp_hArea;
	uint32 *sp_pnWords;		/* samples: a Sample_s, then its return addresses */
	uint32 sp_nMaxWords;
	uint32 sp_nWords;
	uint32 sp_nCount;
	uint32 sp_nLost;
	SampleImage_s *sp_pasImages;
	uint32 sp_nImageCount;
	uint32 sp_nKernelImageCount;
	char sp_zName[64];
	bigtime_t sp_nFinished;
} SampleProfile_s;

static SampleProfile_s g_asProfiles[SAMPLE_MAX_PROFILES];
static volatile int g_nRunning = 0;	/* profiles in SP_RUNNING: the tick's fast path */
SPIN_LOCK( g_sSamplerLock, "sampler_slock" );

/* Called with g_sSamplerLock held */
static SampleProfile_s *find_profile( proc_id hProc, int nState )
{
	int i;

	for ( i = 0; i < SAMPLE_MAX_PROFILES; ++i )
	{
		if ( g_asProfiles[i].sp_nState == nState && g_asProfiles[i].sp_hProc == hProc )
			return ( &g_asProfiles[i] );
	}
	return ( NULL );
}

/* Called with g_sSamplerLock held */
static SampleProfile_s *find_profile_by_pid( int nPid, int nState )
{
	int i;

	for ( i = 0; i < SAMPLE_MAX_PROFILES; ++i )
	{
		if ( g_asProfiles[i].sp_nState == nState && g_asProfiles[i].sp_nPid == nPid )
			return ( &g_asProfiles[i] );
	}
	return ( NULL );
}

/* One word of user memory at nAddr, if its page is present and readable from
   user space in psCtx (the context the CPU is running in): from the timer
   interrupt nothing may fault */
static inline bool read_user_word( MemContext_s *psCtx, uint32 nAddr, uint32 *pnValue )
{
	pgd_t *pPgd;
	pte_t *pPte;

	if ( nAddr < AREA_FIRST_USER_ADDRESS || ( nAddr & 3 ) != 0 )
		return ( false );
	pPgd = pgd_offset( psCtx, nAddr );
	if ( ( PGD_VALUE( *pPgd ) & PTE_PRESENT ) == 0 || PGD_PAGE( *pPgd ) == 0 )
		return ( false );
	pPte = pte_offset( pPgd, nAddr );
	if ( PTE_ISPRESENT( *pPte ) == false || ( PTE_VALUE( *pPte ) & PTE_USER ) == 0 )
		return ( false );
	*pnValue = *( volatile uint32 * )nAddr;
	return ( true );
}

/* The return addresses of the user stack's frames, innermost first: each
   frame is [saved ebp][return address], and the saved ebp is the caller's
   frame, further up the stack */
static uint32 walk_user_stack( MemContext_s *psCtx, uint32 nFrame, uint32 *pnOut, uint32 nMax )
{
	uint32 nDepth = 0;

	while ( nDepth < nMax )
	{
		uint32 nNext, nReturn;

		if ( read_user_word( psCtx, nFrame + 4, &nReturn ) == false || nReturn < AREA_FIRST_USER_ADDRESS )
			break;
		pnOut[nDepth++] = nReturn;
		if ( read_user_word( psCtx, nFrame, &nNext ) == false )
			break;
		/* The stack grows down: a caller's frame is above, and not far */
		if ( nNext <= nFrame || nNext - nFrame > 8 * 1024 * 1024 )
			break;
		nFrame = nNext;
	}
	return ( nDepth );
}

void sampler_tick( SysCallRegs_s *psRegs )
{
	Thread_s *psThread;
	SampleProfile_s *psProfile;

	if ( g_nRunning == 0 )
		return;
	psThread = CURRENT_THREAD;
	if ( psThread == NULL || psThread->tr_psProcess == NULL )
		return;

	spinlock( &g_sSamplerLock );
	psProfile = find_profile( psThread->tr_psProcess->tc_hProcID, SP_RUNNING );
	if ( psProfile != NULL )
	{
		uint32 nRoom = psProfile->sp_nMaxWords - psProfile->sp_nWords;

		if ( nRoom >= sizeof( Sample_s ) / 4 )
		{
			Sample_s *psSample = ( Sample_s * )( psProfile->sp_pnWords + psProfile->sp_nWords );
			uint32 nMaxDepth = nRoom - sizeof( Sample_s ) / 4;
			SysCallRegs_s *psUser = NULL;

			if ( nMaxDepth > SAMPLE_MAX_DEPTH )
				nMaxDepth = SAMPLE_MAX_DEPTH;
			psSample->ss_nThread = psThread->tr_hThreadID;
			psSample->ss_nAddress = psRegs->eip;
			psSample->ss_nDepth = 0;
			if ( ( psRegs->cs & 3 ) == 3 )
			{
				psSample->ss_nUserAddress = psRegs->eip;
				psUser = psRegs;
			}
			else
			{
				/* In the kernel: the frame it was entered with from user
				   space is at the top of the thread's kernel stack (the
				   TSS's esp0 is tc_plKStack, and the CPU pushes below it) */
				SysCallRegs_s *psEntry = ( SysCallRegs_s * )( psThread->tc_plKStack - sizeof( SysCallRegs_s ) / 4 );

				if ( ( psEntry->cs & 3 ) == 3 )
				{
					psSample->ss_nUserAddress = psEntry->eip;
					psUser = psEntry;
				}
				else
					psSample->ss_nUserAddress = 0;
			}
			if ( psUser != NULL && psThread->tr_psProcess->tc_psMemSeg != NULL )
				psSample->ss_nDepth = walk_user_stack( psThread->tr_psProcess->tc_psMemSeg, psUser->ebp, ( uint32 * )( psSample + 1 ), nMaxDepth );
			psProfile->sp_nWords += sizeof( Sample_s ) / 4 + psSample->ss_nDepth;
			psProfile->sp_nCount++;
		}
		else
			psProfile->sp_nLost++;
	}
	spinunlock( &g_sSamplerLock );
}

/* Free what a profile holds; the slot must already be out of everyone's way
   (SP_READING, or taken from SP_DONE under the lock) */
static void free_profile_data( area_id hArea, SampleImage_s *pasImages )
{
	if ( hArea >= 0 )
		delete_area( hArea );
	if ( pasImages != NULL )
		kfree( pasImages );
}

/* Take the image snapshot of a profile that has been moved to SP_FINISHING,
   then make it SP_DONE.  Called without the lock, from a thread that can
   block. */
static void finish_profile( SampleProfile_s *psProfile, Process_s *psProc )
{
	SampleImage_s *pasImages;
	int nCount = 0;
	int nKernel = 0;
	uint32 nFlags;

	pasImages = kmalloc( sizeof( SampleImage_s ) * SAMPLE_MAX_IMAGES * 2, MEMF_KERNEL | MEMF_CLEAR | MEMF_OKTOFAIL );
	if ( pasImages != NULL )
	{
		if ( psProc != NULL )
			nCount = get_image_text_list( psProc, pasImages, SAMPLE_MAX_IMAGES );
		nKernel = get_image_text_list( NULL, pasImages + nCount, SAMPLE_MAX_IMAGES );
	}

	nFlags = spinlock_disable( &g_sSamplerLock );
	psProfile->sp_pasImages = pasImages;
	psProfile->sp_nImageCount = nCount + nKernel;
	psProfile->sp_nKernelImageCount = nKernel;
	if ( psProc != NULL )
	{
		strncpy( psProfile->sp_zName, psProc->tc_zName, sizeof( psProfile->sp_zName ) - 1 );
		psProfile->sp_zName[sizeof( psProfile->sp_zName ) - 1] = '\0';
	}
	psProfile->sp_nFinished = get_system_time();
	psProfile->sp_nState = SP_DONE;
	spinunlock_enable( &g_sSamplerLock, nFlags );
}

/* Move hProc's running profile to SP_FINISHING; NULL if it has none */
static SampleProfile_s *stop_running( proc_id hProc )
{
	SampleProfile_s *psProfile;
	uint32 nFlags;

	nFlags = spinlock_disable( &g_sSamplerLock );
	psProfile = find_profile( hProc, SP_RUNNING );
	if ( psProfile != NULL )
	{
		psProfile->sp_nState = SP_FINISHING;
		g_nRunning--;
	}
	spinunlock_enable( &g_sSamplerLock, nFlags );
	return ( psProfile );
}

void sampler_process_exit( Process_s *psProc )
{
	SampleProfile_s *psProfile;

	if ( g_nRunning == 0 )
		return;
	psProfile = stop_running( psProc->tc_hProcID );
	if ( psProfile != NULL )
		finish_profile( psProfile, psProc );
}

void sampler_process_exec( Process_s *psProc )
{
	SampleProfile_s *psProfile;
	uint32 nFlags;

	if ( g_nRunning == 0 )
		return;
	nFlags = spinlock_disable( &g_sSamplerLock );
	psProfile = find_profile( psProc->tc_hProcID, SP_RUNNING );
	if ( psProfile != NULL )
	{
		psProfile->sp_nCount = 0;
		psProfile->sp_nWords = 0;
		psProfile->sp_nLost = 0;
	}
	spinunlock_enable( &g_sSamplerLock, nFlags );
}

/* Drop hProc's profile in any state but SP_FINISHING and SP_READING */
static void discard_profile( int nPid )
{
	int i;

	for ( i = 0; i < SAMPLE_MAX_PROFILES; ++i )
	{
		SampleProfile_s *psProfile = &g_asProfiles[i];
		area_id hArea = -1;
		SampleImage_s *pasImages = NULL;
		uint32 nFlags;

		nFlags = spinlock_disable( &g_sSamplerLock );
		if ( psProfile->sp_nPid == nPid && ( psProfile->sp_nState == SP_RUNNING || psProfile->sp_nState == SP_DONE ) )
		{
			if ( psProfile->sp_nState == SP_RUNNING )
				g_nRunning--;
			hArea = psProfile->sp_hArea;
			pasImages = psProfile->sp_pasImages;
			psProfile->sp_hArea = -1;
			psProfile->sp_pasImages = NULL;
			psProfile->sp_nState = SP_FREE;
		}
		spinunlock_enable( &g_sSamplerLock, nFlags );
		free_profile_data( hArea, pasImages );
	}
}

static int start_profile( proc_id hProc, int nPid, int nMax )
{
	SampleProfile_s *psProfile = NULL;
	area_id hArea;
	void *pAddress = NULL;
	size_t nSize;
	uint32 nFlags;
	int i;

	if ( nMax <= 0 )
		nMax = SAMPLE_DEFAULT_MAX;
	if ( nMax > SAMPLE_MAX_MAX )
		nMax = SAMPLE_MAX_MAX;

	discard_profile( nPid );

	/* The buffer is written from the timer interrupt: it must never fault */
	nSize = PAGE_ALIGN( nMax * SAMPLE_WORDS_PER_SAMPLE * 4 );
	hArea = create_area( "sampler_buffer", &pAddress, nSize, nSize, AREA_KERNEL | AREA_ANY_ADDRESS | AREA_READ | AREA_WRITE, AREA_FULL_LOCK );
	if ( hArea < 0 )
		return ( -ENOMEM );

	nFlags = spinlock_disable( &g_sSamplerLock );
	for ( i = 0; i < SAMPLE_MAX_PROFILES; ++i )
	{
		if ( g_asProfiles[i].sp_nState == SP_FREE )
		{
			psProfile = &g_asProfiles[i];
			break;
		}
	}
	if ( psProfile == NULL )
	{
		/* Reuse the oldest profile nobody has read */
		for ( i = 0; i < SAMPLE_MAX_PROFILES; ++i )
		{
			if ( g_asProfiles[i].sp_nState == SP_DONE && ( psProfile == NULL || g_asProfiles[i].sp_nFinished < psProfile->sp_nFinished ) )
				psProfile = &g_asProfiles[i];
		}
	}
	if ( psProfile == NULL )
	{
		spinunlock_enable( &g_sSamplerLock, nFlags );
		delete_area( hArea );
		return ( -EBUSY );
	}
	{
		area_id hOldArea = ( psProfile->sp_nState == SP_DONE ) ? psProfile->sp_hArea : -1;
		SampleImage_s *pasOldImages = ( psProfile->sp_nState == SP_DONE ) ? psProfile->sp_pasImages : NULL;

		psProfile->sp_hProc = hProc;
		psProfile->sp_nPid = nPid;
		psProfile->sp_hArea = hArea;
		psProfile->sp_pnWords = pAddress;
		psProfile->sp_nMaxWords = nSize / 4;
		psProfile->sp_nWords = 0;
		psProfile->sp_nCount = 0;
		psProfile->sp_nLost = 0;
		psProfile->sp_pasImages = NULL;
		psProfile->sp_nImageCount = 0;
		psProfile->sp_nKernelImageCount = 0;
		psProfile->sp_zName[0] = '\0';
		psProfile->sp_nState = SP_RUNNING;
		g_nRunning++;
		spinunlock_enable( &g_sSamplerLock, nFlags );
		free_profile_data( hOldArea, pasOldImages );
	}
	return ( 0 );
}

static size_t profile_size( SampleProfile_s *psProfile )
{
	return ( sizeof( SampleHeader_s ) + psProfile->sp_nImageCount * sizeof( SampleImage_s ) + psProfile->sp_nWords * 4 );
}

static int read_profile( int nPid, void *pBuf, int nSize )
{
	SampleProfile_s *psProfile;
	SampleHeader_s sHeader;
	uint8 *pDst = pBuf;
	size_t nNeeded;
	uint32 nFlags;
	int nError = 0;

	nFlags = spinlock_disable( &g_sSamplerLock );
	psProfile = find_profile_by_pid( nPid, SP_DONE );
	if ( psProfile == NULL )
	{
		bool bRunning = find_profile_by_pid( nPid, SP_RUNNING ) != NULL || find_profile_by_pid( nPid, SP_FINISHING ) != NULL;

		spinunlock_enable( &g_sSamplerLock, nFlags );
		return ( bRunning ? -EAGAIN : -ENOENT );
	}
	nNeeded = profile_size( psProfile );
	if ( pBuf == NULL || nSize < ( int )nNeeded )
	{
		spinunlock_enable( &g_sSamplerLock, nFlags );
		return ( ( pBuf == NULL ) ? ( int )nNeeded : -E2BIG );
	}
	psProfile->sp_nState = SP_READING;
	spinunlock_enable( &g_sSamplerLock, nFlags );

	memset( &sHeader, 0, sizeof( sHeader ) );
	sHeader.sh_nMagic = SAMPLE_MAGIC;
	sHeader.sh_nVersion = SAMPLE_VERSION;
	sHeader.sh_nProcess = nPid;
	sHeader.sh_nHz = 1000;
	sHeader.sh_nSampleCount = psProfile->sp_nCount;
	sHeader.sh_nLost = psProfile->sp_nLost;
	sHeader.sh_nImageCount = psProfile->sp_nImageCount;
	sHeader.sh_nKernelImageCount = psProfile->sp_nKernelImageCount;
	sHeader.sh_nSampleWords = psProfile->sp_nWords;
	memcpy( sHeader.sh_zName, psProfile->sp_zName, sizeof( sHeader.sh_zName ) );

	nError = memcpy_to_user( pDst, &sHeader, sizeof( sHeader ) );
	pDst += sizeof( sHeader );
	if ( nError >= 0 && psProfile->sp_nImageCount > 0 )
	{
		nError = memcpy_to_user( pDst, psProfile->sp_pasImages, psProfile->sp_nImageCount * sizeof( SampleImage_s ) );
		pDst += psProfile->sp_nImageCount * sizeof( SampleImage_s );
	}
	if ( nError >= 0 && psProfile->sp_nWords > 0 )
		nError = memcpy_to_user( pDst, psProfile->sp_pnWords, psProfile->sp_nWords * 4 );

	/* Read once: the profile is gone afterwards, also when the copy failed */
	free_profile_data( psProfile->sp_hArea, psProfile->sp_pasImages );
	nFlags = spinlock_disable( &g_sSamplerLock );
	psProfile->sp_hArea = -1;
	psProfile->sp_pasImages = NULL;
	psProfile->sp_nState = SP_FREE;
	spinunlock_enable( &g_sSamplerLock, nFlags );

	return ( ( nError < 0 ) ? nError : ( int )nNeeded );
}

/**
 * sample_profile( nOp, nPid, nArg, pBuf, nSize ): see <atheos/sampler.h>.
 * nPid is what getpid() returns in the process (its main thread's id); 0 is
 * the caller.  Profiling another user's process needs root.
 */
int sys_sample_profile( int nOp, int nPid, int nArg, void *pBuf, int nSize )
{
	Process_s *psCaller = CURRENT_PROC;
	Process_s *psProc = NULL;

	if ( nPid == 0 )
	{
		psProc = psCaller;
		nPid = CURRENT_THREAD->tr_hThreadID;
	}
	if ( nOp == SAMPLE_START || nOp == SAMPLE_STOP )
	{
		if ( psProc == NULL )
		{
			Thread_s *psThread = get_thread_by_handle( nPid );

			if ( psThread == NULL || psThread->tr_psProcess == NULL )
				return ( -ESRCH );
			psProc = psThread->tr_psProcess;
		}
		if ( psProc != psCaller && psProc->pr_nUID != psCaller->pr_nEUID && !is_root( false ) )
			return ( -EPERM );
	}

	switch ( nOp )
	{
		case SAMPLE_START:
			return ( start_profile( psProc->tc_hProcID, nPid, nArg ) );
		case SAMPLE_STOP:
		{
			SampleProfile_s *psProfile = stop_running( psProc->tc_hProcID );

			if ( psProfile == NULL )
				return ( -ENOENT );
			finish_profile( psProfile, psProc );
			return ( 0 );
		}
		case SAMPLE_READ:
			return ( read_profile( nPid, pBuf, nSize ) );
		case SAMPLE_DISCARD:
			discard_profile( nPid );
			return ( 0 );
		default:
			return ( -EINVAL );
	}
}
