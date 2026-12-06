/*
 * sample - the sampling profiler's front end.
 *
 *   sample [-n MAX] [-o FILE] [-t SECONDS] COMMAND [ARGS...]
 *       run COMMAND, sample it until it exits (or, with -t, for SECONDS,
 *       then end it with SIGTERM), write FILE
 *   sample -p PID [-d SECONDS] [-n MAX] [-o FILE]
 *       sample a running process for SECONDS (default 10), write FILE
 *
 * The kernel records the interrupted instruction of the process on every
 * timer tick (1000 a second of the process's CPU time), in the program, its
 * libraries and the kernel, with no rebuild, and the return addresses of the
 * user code's callers (its frame-pointer chain).  FILE (default
 * /tmp/samples.NAME.PID) lists the images and the sampled addresses; on the
 * build machine `sb profile samples` turns it into per-object gmon.out files
 * and a flat profile across all of them.  See <atheos/sampler.h>.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <errno.h>
#include <signal.h>
#include <sys/wait.h>

#include <atheos/types.h>
#include <atheos/syscall.h>
#include <atheos/sampler.h>
#include <atheos/threads.h>

int sample_profile( int nOp, int nProc, int nArg, void *pBuf, int nSize )
{
	int nResult;

	__asm__ __volatile__( "int $0x80"
		: "=a"( nResult )
		: "0"( __NR_sample_profile ), "b"( nOp ), "c"( nProc ), "d"( nArg ), "S"( pBuf ), "D"( nSize )
		: "memory" );
	return nResult;
}

/* signals every thread of a process (libc has it; no header declares it) */
int kill_proc( proc_id hProc, int nSignal );

static void usage( FILE *psStream )
{
	fprintf( psStream,
		"usage: sample [-n MAX] [-o FILE] [-t SECONDS] COMMAND [ARGS...]\n"
		"       sample -p PID [-d SECONDS] [-n MAX] [-o FILE]\n"
		"  -n MAX      room for about MAX samples (default %d, one a millisecond of CPU time;\n"
		"              deep call chains take more room)\n"
		"  -o FILE     write FILE (default /tmp/samples.NAME.PID)\n"
		"  -t SECONDS  end COMMAND with SIGTERM after SECONDS (a GUI program that never quits)\n"
		"  -p PID      sample a running process\n"
		"  -d SECONDS  how long to sample it (default 10)\n",
		SAMPLE_DEFAULT_MAX );
}

/* Samples are of different lengths (their call chains): sort pointers */
static int compare_samples( const void *pA, const void *pB )
{
	const Sample_s *psA = *( const Sample_s * const * )pA;
	const Sample_s *psB = *( const Sample_s * const * )pB;
	const uint32 *pnA = ( const uint32 * )( psA + 1 );
	const uint32 *pnB = ( const uint32 * )( psB + 1 );
	uint32 i;

	if ( psA->ss_nAddress != psB->ss_nAddress )
		return ( psA->ss_nAddress < psB->ss_nAddress ) ? -1 : 1;
	if ( psA->ss_nUserAddress != psB->ss_nUserAddress )
		return ( psA->ss_nUserAddress < psB->ss_nUserAddress ) ? -1 : 1;
	if ( psA->ss_nThread != psB->ss_nThread )
		return ( psA->ss_nThread < psB->ss_nThread ) ? -1 : 1;
	for ( i = 0; i < psA->ss_nDepth && i < psB->ss_nDepth; i++ )
	{
		if ( pnA[i] != pnB[i] )
			return ( pnA[i] < pnB[i] ) ? -1 : 1;
	}
	if ( psA->ss_nDepth != psB->ss_nDepth )
		return ( psA->ss_nDepth < psB->ss_nDepth ) ? -1 : 1;
	return 0;
}

/* Read pid's finished profile and write it as text */
static int write_profile( int nPid, const char *pzOutput )
{
	SampleHeader_s *psHeader;
	SampleImage_s *pasImages;
	uint32 *pnWords;
	Sample_s **apsSamples;
	uint32 nCount;
	uint32 nWord;
	char zPath[300];
	FILE *psFile;
	char *pBuf;
	int nSize;
	int nResult;
	uint32 i;

	for ( i = 0; i < 300; i++ )
	{
		nSize = sample_profile( SAMPLE_READ, nPid, 0, NULL, 0 );
		if ( nSize != -EAGAIN )
			break;
		usleep( 100000 );	/* the exiting process is still taking the snapshot */
	}
	if ( nSize < 0 )
	{
		fprintf( stderr, "sample: no profile for process %d: %s\n", nPid, strerror( -nSize ) );
		return -1;
	}
	pBuf = malloc( nSize );
	if ( pBuf == NULL )
	{
		fprintf( stderr, "sample: out of memory\n" );
		return -1;
	}
	nResult = sample_profile( SAMPLE_READ, nPid, 0, pBuf, nSize );
	if ( nResult < 0 )
	{
		fprintf( stderr, "sample: reading the profile failed: %s\n", strerror( -nResult ) );
		free( pBuf );
		return -1;
	}

	psHeader = ( SampleHeader_s * )pBuf;
	pasImages = ( SampleImage_s * )( psHeader + 1 );
	pnWords = ( uint32 * )( pasImages + psHeader->sh_nImageCount );
	if ( psHeader->sh_nVersion != SAMPLE_VERSION )
	{
		fprintf( stderr, "sample: the kernel's profile is version %u, this program reads %u\n", psHeader->sh_nVersion, SAMPLE_VERSION );
		free( pBuf );
		return -1;
	}

	/* Index the samples: each is a Sample_s and then its return addresses */
	apsSamples = malloc( sizeof( Sample_s * ) * ( psHeader->sh_nSampleCount + 1 ) );
	if ( apsSamples == NULL )
	{
		fprintf( stderr, "sample: out of memory\n" );
		free( pBuf );
		return -1;
	}
	nCount = 0;
	for ( nWord = 0; nCount < psHeader->sh_nSampleCount && nWord + sizeof( Sample_s ) / 4 <= psHeader->sh_nSampleWords; )
	{
		Sample_s *psSample = ( Sample_s * )( pnWords + nWord );

		apsSamples[nCount++] = psSample;
		nWord += sizeof( Sample_s ) / 4 + psSample->ss_nDepth;
	}

	if ( pzOutput == NULL )
	{
		const char *pzName = psHeader->sh_zName[0] != '\0' ? psHeader->sh_zName : "process";

		snprintf( zPath, sizeof( zPath ), "/tmp/samples.%s.%d", pzName, nPid );
		for ( i = 0; zPath[i] != '\0'; i++ )
			if ( zPath[i] == ' ' )
				zPath[i] = '_';
		pzOutput = zPath;
	}
	psFile = fopen( pzOutput, "w" );
	if ( psFile == NULL )
	{
		fprintf( stderr, "sample: %s: %s\n", pzOutput, strerror( errno ) );
		free( pBuf );
		return -1;
	}

	fprintf( psFile, "# Syllable sampling profile, version %u\n", psHeader->sh_nVersion );
	fprintf( psFile, "process %u %s\n", psHeader->sh_nProcess, psHeader->sh_zName );
	fprintf( psFile, "hz %u\n", psHeader->sh_nHz );
	fprintf( psFile, "samples %u lost %u\n", psHeader->sh_nSampleCount, psHeader->sh_nLost );
	fprintf( psFile, "# image TEXT-ADDRESS SIZE LINK-ADDRESS user|kernel PATH\n" );
	for ( i = 0; i < psHeader->sh_nImageCount; i++ )
	{
		SampleImage_s *psImage = &pasImages[i];

		fprintf( psFile, "image %08x %08x %08x %s %s\n", psImage->si_nTextAddress, psImage->si_nTextSize,
			psImage->si_nLinkAddress, psImage->si_nKernel ? "kernel" : "user", psImage->si_zPath );
	}

	/* One line per distinct address, thread and call chain, with its count */
	qsort( apsSamples, nCount, sizeof( Sample_s * ), compare_samples );
	fprintf( psFile, "# at ADDRESS USER-ADDRESS THREAD COUNT [RETURN-ADDRESS...]\n"
		"# USER-ADDRESS: where a kernel sample's thread came from user space; the return addresses\n"
		"# are the user code's callers, innermost first\n" );
	for ( i = 0; i < nCount; )
	{
		uint32 j = i + 1;
		uint32 *pnCallers = ( uint32 * )( apsSamples[i] + 1 );
		uint32 k;

		while ( j < nCount && compare_samples( &apsSamples[i], &apsSamples[j] ) == 0 )
			j++;
		fprintf( psFile, "at %08x %08x %u %u", apsSamples[i]->ss_nAddress, apsSamples[i]->ss_nUserAddress, apsSamples[i]->ss_nThread, j - i );
		for ( k = 0; k < apsSamples[i]->ss_nDepth; k++ )
			fprintf( psFile, " %08x", pnCallers[k] );
		fputc( '\n', psFile );
		i = j;
	}
	fclose( psFile );
	free( apsSamples );

	fprintf( stderr, "sample: %u samples (%u lost), %u images: %s\n", psHeader->sh_nSampleCount,
		psHeader->sh_nLost, psHeader->sh_nImageCount, pzOutput );
	free( pBuf );
	return 0;
}

int main( int argc, char **argv )
{
	const char *pzOutput = NULL;
	int nMax = 0;
	int nPid = -1;
	int nSeconds = 10;
	int nTimeLimit = 0;
	int nOpt;
	int nError;

	while ( ( nOpt = getopt( argc, argv, "+n:o:p:d:t:h" ) ) != -1 )
	{
		switch ( nOpt )
		{
			case 'n':
				nMax = atoi( optarg );
				break;
			case 'o':
				pzOutput = optarg;
				break;
			case 'p':
				nPid = atoi( optarg );
				break;
			case 'd':
				nSeconds = atoi( optarg );
				break;
			case 't':
				nTimeLimit = atoi( optarg );
				break;
			case 'h':
				usage( stdout );
				return 0;
			default:
				usage( stderr );
				return 1;
		}
	}

	if ( nPid >= 0 )
	{
		nError = sample_profile( SAMPLE_START, nPid, nMax, NULL, 0 );
		if ( nError < 0 )
		{
			fprintf( stderr, "sample: can't sample process %d: %s\n", nPid, strerror( -nError ) );
			return 1;
		}
		sleep( nSeconds );
		nError = sample_profile( SAMPLE_STOP, nPid, 0, NULL, 0 );
		if ( nError < 0 && nError != -ENOENT )	/* ENOENT: it exited, and the profile is finished */
		{
			fprintf( stderr, "sample: stopping failed: %s\n", strerror( -nError ) );
			return 1;
		}
		return write_profile( nPid, pzOutput ) < 0 ? 1 : 0;
	}

	if ( optind >= argc )
	{
		usage( stderr );
		return 1;
	}

	nPid = fork();
	if ( nPid < 0 )
	{
		perror( "sample: fork" );
		return 1;
	}
	if ( nPid == 0 )
	{
		/* Sample ourselves; exec() starts the count again for the new program */
		nError = sample_profile( SAMPLE_START, 0, nMax, NULL, 0 );
		if ( nError < 0 )
		{
			fprintf( stderr, "sample: can't start sampling: %s\n", strerror( -nError ) );
			_exit( 127 );
		}
		execvp( argv[optind], &argv[optind] );
		fprintf( stderr, "sample: %s: %s\n", argv[optind], strerror( errno ) );
		_exit( 127 );
	}

	/* Let ^C and kill reach the child; we wait for it and then write */
	signal( SIGINT, SIG_IGN );
	signal( SIGTERM, SIG_IGN );
	{
		int nStatus;
		int nWaited = 0;	/* tenths of a second */
		proc_id hProc = get_thread_proc( nPid );

		for ( ;; )
		{
			int nResult = waitpid( nPid, &nStatus, ( nTimeLimit > 0 ) ? WNOHANG : 0 );

			if ( nResult == nPid || ( nResult < 0 && errno != EINTR ) )
				break;	/* sample_profile( SAMPLE_READ ) waits for the last thread */
			if ( nTimeLimit > 0 && nResult == 0 )
			{
				usleep( 100000 );
				/* kill() reaches only the main thread here: a GUI program's
				   window threads would live on, so signal every thread */
				if ( ++nWaited == nTimeLimit * 10 )
					kill_proc( hProc, SIGTERM );
				else if ( nWaited == nTimeLimit * 10 + 50 )
					kill_proc( hProc, SIGKILL );	/* it ignored SIGTERM for 5 s */
			}
		}
	}
	return write_profile( nPid, pzOutput ) < 0 ? 1 : 0;
}
