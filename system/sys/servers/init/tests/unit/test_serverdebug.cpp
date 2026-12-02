/*
 *  The servers' debug switch (<servers/libserver/debug.h>): the kernel's
 *  debug= list, SERVER_DEBUG's values, M_SERVER_SET_DEBUG in os::ServerCore,
 *  and "debug = true" in a service file.
 *
 *  On Syllable the switch's word is in libsyllable (util/serverdebug.cpp);
 *  here a plain one stands in for it.
 */
#include <stdlib.h>
#include <string>
#define __SERVER_DEBUG_NO_KDEBUG
#include <servers/libserver/debug.h>
#include <servers/libserver/servercore.h>
#include <servers/libserver/protocol.h>
#include <util/message.h>
#include "test.h"

using namespace os;

static volatile int g_nTestDebug = 0;

volatile int *os::server_debug_word()
{
	return &g_nTestDebug;
}

TEST( debug_arg_names_the_service )
{
	CHECK( server_debug_arg_matches( "root=/dev/disk/ata/hda/0 debug=inputserver quiet=true", "inputserver" ) );
	CHECK( server_debug_arg_matches( "debug=inputserver,appserver", "appserver" ) );
	CHECK( server_debug_arg_matches( "debug=inputserver,appserver", "inputserver" ) );
	CHECK( server_debug_arg_matches( "debug=a,b,registrar", "registrar" ) );
	CHECK( !server_debug_arg_matches( "debug=inputserver,appserver", "registrar" ) );
	/* whole names only */
	CHECK( !server_debug_arg_matches( "debug=input", "inputserver" ) );
	CHECK( !server_debug_arg_matches( "debug=inputserverx", "inputserver" ) );
	CHECK( !server_debug_arg_matches( "debug=appserver", "app" ) );
}

TEST( debug_arg_all )
{
	CHECK( server_debug_arg_matches( "debug=all", "inputserver" ) );
	CHECK( server_debug_arg_matches( "debug=registrar,all", "mediaserver" ) );
	/* a program init didn't start (no INIT_SERVICE) only matches all */
	CHECK( server_debug_arg_matches( "debug=all", NULL ) );
	CHECK( !server_debug_arg_matches( "debug=inputserver", NULL ) );
	CHECK( !server_debug_arg_matches( "debug=allx", "inputserver" ) );
}

TEST( debug_arg_other_arguments )
{
	/* the kernel's own debug_* arguments aren't it */
	CHECK( !server_debug_arg_matches( "debug_port=1 debug_baudrate=115200 debug_plaintext=true", "inputserver" ) );
	CHECK( !server_debug_arg_matches( "xdebug=inputserver", "inputserver" ) );
	CHECK( !server_debug_arg_matches( "debug inputserver", "inputserver" ) );
	CHECK( server_debug_arg_matches( "debug_port=1 debug=inputserver debug_plaintext=true", "inputserver" ) );
	/* empty, missing, empty items */
	CHECK( !server_debug_arg_matches( "", "inputserver" ) );
	CHECK( !server_debug_arg_matches( NULL, "inputserver" ) );
	CHECK( !server_debug_arg_matches( "debug=", "inputserver" ) );
	CHECK( !server_debug_arg_matches( "debug=", "" ) );
	CHECK( !server_debug_arg_matches( "debug=,,", "inputserver" ) );
	CHECK( server_debug_arg_matches( "debug=,inputserver,", "inputserver" ) );
	/* every debug= counts; tabs and newlines separate too */
	CHECK( server_debug_arg_matches( "debug=appserver debug=inputserver", "inputserver" ) );
	CHECK( server_debug_arg_matches( "quiet=true\tdebug=inputserver\n", "inputserver" ) );
	/* at the very end, and the very start */
	CHECK( server_debug_arg_matches( "a=b debug=registrar", "registrar" ) );
	CHECK( server_debug_arg_matches( "debug=registrar a=b", "registrar" ) );
}

TEST( debug_env_values )
{
	CHECK( server_debug_value_on( "1" ) );
	CHECK( server_debug_value_on( "true" ) );
	CHECK( server_debug_value_on( "TRUE" ) );
	CHECK( server_debug_value_on( "yes" ) );
	CHECK( server_debug_value_on( "On" ) );
	CHECK( !server_debug_value_on( NULL ) );
	CHECK( !server_debug_value_on( "" ) );
	CHECK( !server_debug_value_on( "0" ) );
	CHECK( !server_debug_value_on( "false" ) );
	CHECK( !server_debug_value_on( "off" ) );
	CHECK( !server_debug_value_on( "truex" ) );
	CHECK( !server_debug_value_on( "tru" ) );
}

TEST( debug_switch_set )
{
	server_set_debug( true );
	CHECK( server_debug_enabled() );
	server_set_debug( false );
	CHECK( !server_debug_enabled() );
}

class DebugServer : public ServerCore
{
public:
	DebugServer() : ServerCore( "debug_server" ) {}
protected:
	virtual void QuitLooper() {}
};

static bool reply_debug( const Message &cReply )
{
	bool b = false;
	cReply.FindBool( "debug", &b );
	return b;
}

TEST( servercore_set_debug )
{
	DebugServer s;
	server_set_debug( false );

	Message::test_replies().clear();
	Message cOn( M_SERVER_SET_DEBUG );
	cOn.SetSourceWaiting( true );
	cOn.AddBool( "debug", true );
	CHECK( s.HandleServerMessage( &cOn ) );
	CHECK( server_debug_enabled() );
	CHECK_EQ( (int)Message::test_replies().size(), 1 );
	if( !Message::test_replies().empty() )
	{
		const Message &r = Message::test_replies()[0];
		CHECK_EQ( r.GetCode(), (int)M_SERVER_SET_DEBUG );
		int32 nError = 1;
		r.FindInt32( "error", &nError );
		CHECK_EQ( nError, 0 );
		CHECK( reply_debug( r ) );
	}

	/* no "debug": only asks */
	Message::test_replies().clear();
	Message cAsk( M_SERVER_SET_DEBUG );
	cAsk.SetSourceWaiting( true );
	CHECK( s.HandleServerMessage( &cAsk ) );
	CHECK( server_debug_enabled() );
	CHECK( !Message::test_replies().empty() && reply_debug( Message::test_replies()[0] ) );

	Message::test_replies().clear();
	Message cOff( M_SERVER_SET_DEBUG );
	cOff.SetSourceWaiting( true );
	cOff.AddBool( "debug", false );
	CHECK( s.HandleServerMessage( &cOff ) );
	CHECK( !server_debug_enabled() );
	CHECK( !Message::test_replies().empty() && !reply_debug( Message::test_replies()[0] ) );
	CHECK( !s.IsQuitting() );

	/* without a reply port: set, nothing sent */
	Message::test_replies().clear();
	Message cQuiet( M_SERVER_SET_DEBUG );
	cQuiet.AddBool( "debug", true );
	CHECK( s.HandleServerMessage( &cQuiet ) );
	CHECK( server_debug_enabled() );
	CHECK_EQ( (int)Message::test_replies().size(), 0 );
	server_set_debug( false );
}

TEST( server_handle_debug_other_messages )
{
	Message cPing( M_SERVER_PING );
	bool bChanged = true;
	CHECK( !server_handle_debug( &cPing, &bChanged ) );
	Message cAsk( M_SERVER_SET_DEBUG );
	CHECK( server_handle_debug( &cAsk, &bChanged ) );
	CHECK( !bChanged );
}
