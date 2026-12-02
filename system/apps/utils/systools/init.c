/*
 * init: the first userland process.  The kernel runs
 * /boot/system/programs/init [-p appserver] [bootmode].
 *
 * It sets up the root symlinks and runs /system/early-start.sh if there is
 * one, then hands over to init_server (/system/servers/init_server), which
 * starts and supervises the services in /system/config/services/.
 *
 * The old boot is still here: init forks the appserver and becomes
 * /system/start.sh.  It runs when init_server isn't installed or can't be
 * started, with bootmode=legacy, and when init_server falls back to it
 * (init --legacy ...).
 */
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <getopt.h>
#include <errno.h>

#define INIT_SERVER "/system/servers/init_server"

int main( int argc, char **argv )
{
	char *pzAppserver = "/system/appserver", *pzASName;
	char *pzBootMode = "normal";
	int bLegacy = 0;
	int c, i, j;

	/* --legacy: init_server sent us back; the setup below is already done */
	for( i = 1, j = 1; i < argc; i++ )
	{
		if( strcmp( argv[i], "--legacy" ) == 0 )
			bLegacy = 1;
		else
			argv[j++] = argv[i];
	}
	argv[j] = NULL;
	argc = j;

	/* Parse command line */
	while( (c = getopt( argc, argv, "p:" )) != EOF )
	{
		switch( c )
		{
			case 'p':
				pzAppserver = optarg;
				break;

			default:
				break;
		}
	}

	/* Grab boot mode if specified */
	if( optind < argc )
		pzBootMode = argv[optind];

	/* Determine name of appserver executable from path */
	if( (pzASName = strrchr( pzAppserver, '/' )) != NULL )
		++pzASName;
	else
		pzASName = pzAppserver;

	if( !bLegacy )
	{
		symlink( "boot/system", "/system" );
		symlink( "boot/bin", "/bin" );
		symlink( "boot/usr", "/usr" );
		symlink( "boot/usr", "/resources" );

		/* Optional: a missing early-start.sh used to stop the boot */
		if( access( "/system/early-start.sh", F_OK ) == 0 && system( "/system/early-start.sh" ) ) {
			printf( "Failed to run /system/early-start.sh script!\n" );
			exit( EXIT_FAILURE );
		}

		symlink( "boot/etc", "/etc" );
		symlink( "boot/home", "/home" );
		symlink( "boot/var", "/var" );
		symlink( "boot/tmp", "/tmp" );
		/* start.sh makes these too, but services can start before it runs */
		symlink( "boot/applications", "/applications" );
		symlink( "boot/documentation", "/documentation" );

		if( strcmp( pzBootMode, "legacy" ) != 0 && access( INIT_SERVER, X_OK ) == 0 )
		{
			/* init_server gets our arguments as they came from the kernel */
			argv[0] = "init_server";
			optind = 1;
			execv( INIT_SERVER, argv );
			printf( "init: can't run %s (%s); using the old boot\n", INIT_SERVER, strerror( errno ) );
		}
	}

	if( fork() == 0 ) {
		execl( pzAppserver, pzASName, NULL );
		exit( EXIT_FAILURE );
	}

	execl( "/system/start.sh", "start.sh", pzBootMode, NULL );
	printf( "Failed to run /system/start.sh script!\n" );

	return( EXIT_FAILURE );
}
