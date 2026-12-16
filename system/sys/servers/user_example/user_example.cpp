/*
 *  user_example: a client of user_example_server (README.md), and the
 *  template for talking to a user server.
 *
 *      user_example [--uid N] whoami
 *      user_example [--uid N] greet [NAME]
 *      user_example [--uid N] set-greeting TEXT
 *      user_example [--uid N] quit
 *
 *  It finds the server with os::ServerLink's PER_USER constructor: the
 *  port "l:user_example:<uid>" for the uid it runs as, or --uid N's
 *  (SetUid(), what a root system server does to reach one user's server).
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <string>
#include <util/serverlink.h>
#include <util/message.h>
#include <syllable/messages.h>

#include "user_example_protocol.h"

using namespace os;

static int usage()
{
	fprintf( stderr, "usage: user_example [--uid N] whoami | greet [NAME] | set-greeting TEXT | quit\n" );
	return 2;
}

int main( int argc, char **argv )
{
	int nArg = 1;
	int nUid = -1;
	if( nArg + 1 < argc && strcmp( argv[nArg], "--uid" ) == 0 )
	{
		nUid = atoi( argv[nArg + 1] );
		nArg += 2;
	}
	if( nArg >= argc )
		return usage();
	std::string cCommand = argv[nArg++];

	ServerLink cLink( USER_EXAMPLE_SERVER_NAME, USER_EXAMPLE_SERVICE, ServerLink::PER_USER, nUid );

	Message cRequest, cReply;
	if( cCommand == "whoami" )
		cRequest.SetCode( USER_EXAMPLE_WHOAMI );
	else if( cCommand == "greet" )
	{
		cRequest.SetCode( USER_EXAMPLE_GREET );
		if( nArg < argc )
			cRequest.AddString( "name", argv[nArg] );
	}
	else if( cCommand == "set-greeting" )
	{
		if( nArg >= argc )
			return usage();
		cRequest.SetCode( USER_EXAMPLE_SET_GREETING );
		cRequest.AddString( "greeting", argv[nArg] );
	}
	else if( cCommand == "quit" )
		cRequest.SetCode( M_SERVER_QUIT );
	else
		return usage();

	std::string cReason;
	status_t nError = cLink.SendRequest( &cRequest, &cReply, &cReason );
	if( nError < 0 )
	{
		fprintf( stderr, "user_example: %s: %s\n", cLink.GetPortName().c_str(), cReason.c_str() );
		return 1;
	}

	if( cCommand == "whoami" )
	{
		int32 nRUid = -1, nGid = -1, nPid = -1, nGreets = 0;
		std::string cUser, cHome, cPort, cConfig;
		bool bUnderInit = false;
		cReply.FindInt32( "uid", &nRUid );
		cReply.FindInt32( "gid", &nGid );
		cReply.FindInt32( "pid", &nPid );
		cReply.FindInt32( "greets", &nGreets );
		cReply.FindString( "user", &cUser );
		cReply.FindString( "home", &cHome );
		cReply.FindString( "port_name", &cPort );
		cReply.FindString( "config_path", &cConfig );
		cReply.FindBool( "under_init", &bUnderInit );
		printf( "user        %s (uid %d, gid %d)\n", cUser.c_str(), (int)nRUid, (int)nGid );
		printf( "home        %s\n", cHome.c_str() );
		printf( "pid         %d\n", (int)nPid );
		printf( "port        %s\n", cPort.c_str() );
		printf( "config      %s\n", cConfig.c_str() );
		printf( "under init  %s\n", bUnderInit ? "yes" : "no" );
		printf( "greets      %d\n", (int)nGreets );
	}
	else if( cCommand == "greet" )
	{
		std::string cText;
		cReply.FindString( "text", &cText );
		printf( "%s\n", cText.c_str() );
	}
	else if( cCommand == "set-greeting" )
	{
		std::string cPath;
		cReply.FindString( "config_path", &cPath );
		printf( "saved in %s\n", cPath.c_str() );
	}
	else
		printf( "asked %s to quit\n", cLink.GetPortName().c_str() );
	return 0;
}
