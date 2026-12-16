/*
 *  libserver's os::ServerCore: what it does with each control message, its
 *  hooks, the config file and the command line.  Built against the stand-in
 *  os::Message (stubs/util/message.h), which keeps the replies sent.
 */
#include <stdlib.h>
#include <stdio.h>
#include <unistd.h>
#include <errno.h>
#include <string>
#include <servers/libserver/servercore.h>
#include <servers/libserver/protocol.h>
#include <util/message.h>
#include "test.h"

using namespace os;

/* A server that records what ServerCore called */
class FakeServer : public ServerCore
{
public:
	FakeServer( const std::string &cName = "fake_server", Scope eScope = SYSTEM, int nUid = -1 )
		: ServerCore( cName, eScope, nUid ), m_nSaves( 0 ), m_nLoads( 0 ), m_nQuits( 0 ), m_nLogins( 0 ), m_nShutdowns( 0 ), m_nHookError( 0 ) {}

	virtual void SaveState() { m_nSaves++; }
	virtual void ConfigLoaded() { m_nLoads++; }
	virtual status_t LoadUserConfig( const std::string &cUser, const std::string &cHome )
	{
		m_cHooks += "load(" + cUser + "," + cHome + ")";
		return m_nHookError;
	}
	virtual status_t SaveUserConfig( const std::string &cUser, const std::string &cHome )
	{
		m_cHooks += "save(" + cUser + "," + cHome + ")";
		return m_nHookError;
	}
	virtual void SystemLogin( Message * ) { m_nLogins++; }
	virtual void SystemShutdown( Message * ) { m_nShutdowns++; }

	int m_nSaves, m_nLoads, m_nQuits, m_nLogins, m_nShutdowns;
	status_t m_nHookError;
	std::string m_cHooks;

protected:
	virtual void QuitLooper() { m_nQuits++; }
};

static std::vector<Message> &replies()
{
	return Message::test_replies();
}

/* The message, sent with a reply port */
static Message request( int nCode )
{
	Message cMsg( nCode );
	cMsg.SetSourceWaiting( true );
	return cMsg;
}

static int reply_error( size_t nIndex = 0 )
{
	int32 nError = 12345;
	if( nIndex < replies().size() )
		replies()[nIndex].FindInt32( "error", &nError );
	return nError;
}

/* As init starts a server, or not */
static void under_init( bool bUnder )
{
	if( bUnder )
		setenv( INIT_SERVICE_ENV, "fake", 1 );
	else
		unsetenv( INIT_SERVICE_ENV );
}

TEST( servercore_ping_replies_at_once )
{
	replies().clear();
	FakeServer s;
	Message cPing = request( M_SERVER_PING );
	CHECK( s.HandleServerMessage( &cPing ) );
	CHECK_EQ( (int)replies().size(), 1 );
	if( !replies().empty() )
		CHECK_EQ( replies()[0].GetCode(), (int)M_SERVER_PING );
	CHECK_EQ( s.m_nQuits, 0 );
	CHECK_EQ( s.m_nSaves, 0 );

	/* no reply port: handled, nothing sent */
	replies().clear();
	Message cNoReply( M_SERVER_PING );
	CHECK( s.HandleServerMessage( &cNoReply ) );
	CHECK_EQ( (int)replies().size(), 0 );
}

TEST( servercore_quit_saves_and_exits_0 )
{
	replies().clear();
	under_init( true );
	FakeServer s;
	Message cQuit = request( M_SERVER_QUIT );
	CHECK( s.HandleServerMessage( &cQuit ) );
	CHECK_EQ( s.m_nSaves, 1 );
	CHECK_EQ( s.m_nQuits, 1 );
	CHECK( s.IsQuitting() );
	CHECK_EQ( s.GetExitStatus(), 0 );
	CHECK_EQ( ServerCore::GetLastExitStatus(), 0 );
	CHECK_EQ( reply_error(), 0 );
	if( !replies().empty() )
		CHECK_EQ( replies()[0].GetCode(), (int)M_SERVER_QUIT );
	under_init( false );
}

TEST( servercore_restart_under_init_exits_75 )
{
	replies().clear();
	under_init( true );
	FakeServer s;
	CHECK( s.IsUnderInit() );
	Message cRestart = request( M_SERVER_RESTART );
	CHECK( s.HandleServerMessage( &cRestart ) );
	CHECK_EQ( s.m_nSaves, 1 );
	CHECK_EQ( s.m_nQuits, 1 );
	CHECK_EQ( s.GetExitStatus(), (int)SERVER_EXIT_RESTART );
	CHECK_EQ( ServerCore::GetLastExitStatus(), 75 );
	CHECK_EQ( reply_error(), 0 );
	under_init( false );
}

TEST( servercore_restart_not_under_init_just_quits )
{
	/* run by hand: nobody would start it again */
	under_init( false );
	FakeServer s;
	CHECK( !s.IsUnderInit() );
	Message cRestart( M_SERVER_RESTART );
	s.HandleServerMessage( &cRestart );
	CHECK_EQ( s.m_nSaves, 1 );
	CHECK_EQ( s.GetExitStatus(), 0 );

	/* --standalone, though init's variable is there */
	under_init( true );
	FakeServer s2;
	s2.SetStandalone( true );
	CHECK( !s2.IsUnderInit() );
	Message cRestart2( M_SERVER_RESTART );
	s2.HandleServerMessage( &cRestart2 );
	CHECK_EQ( s2.GetExitStatus(), 0 );
	under_init( false );
}

TEST( servercore_exit_once )
{
	FakeServer s;
	s.Exit( 3 );
	s.Exit( 0 );
	Message cQuit( M_SERVER_QUIT );
	s.HandleServerMessage( &cQuit );
	CHECK_EQ( s.m_nQuits, 1 );
	CHECK_EQ( s.GetExitStatus(), 3 );		/* the first one */
}

TEST( servercore_other_messages_not_handled )
{
	replies().clear();
	FakeServer s;
	Message cOther = request( 12345 );
	CHECK( !s.HandleServerMessage( &cOther ) );
	Message cReady = request( M_SERVER_READY );
	CHECK( !s.HandleServerMessage( &cReady ) );
	CHECK_EQ( (int)replies().size(), 0 );
	CHECK_EQ( s.m_nQuits + s.m_nSaves + s.m_nLoads, 0 );
}

TEST( servercore_config_path )
{
	ServerCore::SetArgs( ServerArgs() );
	FakeServer s( "media_server" );
	CHECK_EQ( s.GetConfigPath(), "/system/config/media_server" );
	CHECK( !s.IsStandalone() );

	ServerArgs cArgs;
	cArgs.m_cConfigPath = "/tmp/other.cfg";
	cArgs.m_bStandalone = true;
	ServerCore::SetArgs( cArgs );
	FakeServer s2( "media_server" );
	CHECK_EQ( s2.GetConfigPath(), "/tmp/other.cfg" );
	CHECK( s2.IsStandalone() );
	ServerCore::SetArgs( ServerArgs() );
}

TEST( servercore_load_default_config )
{
	std::string cDir = test::scratch_dir( "servercore_load" );
	test::write_file( cDir + "/fake_server", "greeting = hello\ncount = 3\n" );
	replies().clear();
	FakeServer s;
	s.SetConfigPath( cDir + "/fake_server" );
	s.GetConfig().Set( "stale", "yes" );
	Message cLoad = request( M_SERVER_LOAD_DEFAULT_CONFIG );
	CHECK( s.HandleServerMessage( &cLoad ) );
	CHECK_EQ( reply_error(), 0 );
	CHECK_EQ( s.m_nLoads, 1 );
	CHECK_EQ( s.GetConfig().GetString( "greeting" ), "hello" );
	CHECK_EQ( s.GetConfig().GetInt( "count" ), 3 );
	CHECK( !s.GetConfig().Has( "stale" ) );		/* read afresh, not added to */

	/* the file changes: read again */
	test::write_file( cDir + "/fake_server", "greeting = hi again\n" );
	Message cLoad2( M_SERVER_LOAD_DEFAULT_CONFIG );
	s.HandleServerMessage( &cLoad2 );
	CHECK_EQ( s.GetConfig().GetString( "greeting" ), "hi again" );
	CHECK( !s.GetConfig().Has( "count" ) );
	CHECK_EQ( s.m_nLoads, 2 );
}

TEST( servercore_load_default_config_missing_and_bad )
{
	std::string cDir = test::scratch_dir( "servercore_load_bad" );
	FakeServer s;
	/* no file: the defaults (empty), not an error */
	s.SetConfigPath( cDir + "/none" );
	s.GetConfig().Set( "x", "1" );
	CHECK_EQ( s.LoadDefaultConfig(), 0 );
	CHECK( !s.GetConfig().Has( "x" ) );

	/* a bad file: an error, and the config as it was */
	test::write_file( cDir + "/bad", "greeting = hello\nthis line has no equals sign\n" );
	s.SetConfigPath( cDir + "/bad" );
	s.GetConfig().Set( "kept", "yes" );
	replies().clear();
	Message cLoad = request( M_SERVER_LOAD_DEFAULT_CONFIG );
	s.HandleServerMessage( &cLoad );
	CHECK_EQ( reply_error(), -EINVAL );
	CHECK_EQ( s.m_nLoads, 0 );			/* ConfigLoaded() only after a good read */
	CHECK_EQ( s.GetConfig().GetString( "kept" ), "yes" );
}

TEST( servercore_save_default_config )
{
	std::string cDir = test::scratch_dir( "servercore_save" );
	replies().clear();
	FakeServer s;
	s.SetConfigPath( cDir + "/fake_server" );
	s.GetConfig().Set( "greeting", "saved" );
	Message cSave = request( M_SERVER_SAVE_DEFAULT_CONFIG );
	CHECK( s.HandleServerMessage( &cSave ) );
	CHECK_EQ( reply_error(), 0 );
	CHECK_EQ( test::read_file( cDir + "/fake_server" ), "greeting = saved\n" );

	/* a folder that isn't there: an error */
	replies().clear();
	s.SetConfigPath( cDir + "/no/such/dir/fake_server" );
	Message cSave2 = request( M_SERVER_SAVE_DEFAULT_CONFIG );
	s.HandleServerMessage( &cSave2 );
	CHECK( reply_error() < 0 );
}

TEST( servercore_user_config_hooks )
{
	replies().clear();
	FakeServer s;
	Message cLoad = request( M_SERVER_LOAD_USER_CONFIG );
	cLoad.AddInt32( "uid", 1000 );
	cLoad.AddInt32( "gid", 100 );
	cLoad.AddString( "user", "rick" );
	cLoad.AddString( "home", "/home/rick" );
	CHECK( s.HandleServerMessage( &cLoad ) );
	CHECK_EQ( s.m_cHooks, "load(rick,/home/rick)" );
	CHECK_EQ( s.GetUser().m_nUid, 1000 );
	CHECK_EQ( s.GetUser().m_nGid, 100 );
	CHECK_EQ( s.GetUser().m_cUser, "rick" );
	CHECK_EQ( s.GetUser().m_cHome, "/home/rick" );
	CHECK_EQ( reply_error(), 0 );

	Message cSave = request( M_SERVER_SAVE_USER_CONFIG );
	cSave.AddString( "user", "anna" );
	cSave.AddString( "home", "/home/anna" );
	s.m_nHookError = -EIO;
	s.HandleServerMessage( &cSave );
	CHECK_EQ( s.m_cHooks, "load(rick,/home/rick)save(anna,/home/anna)" );
	CHECK_EQ( s.GetUser().m_nUid, -1 );		/* not given */
	CHECK_EQ( reply_error( 1 ), -EIO );		/* the hook's error goes back */
	CHECK_EQ( s.m_nQuits, 0 );
}

TEST( servercore_user_config_needs_a_user )
{
	replies().clear();
	FakeServer s;
	Message cLoad = request( M_SERVER_LOAD_USER_CONFIG );
	cLoad.AddInt32( "uid", 1000 );
	CHECK( s.HandleServerMessage( &cLoad ) );
	CHECK_EQ( reply_error(), -EINVAL );
	CHECK_EQ( s.m_cHooks, "" );
}

TEST( servercore_system_broadcasts )
{
	FakeServer s;
	Message cLogin( M_SYSTEM_LOGIN ), cShutdown( M_SYSTEM_SHUTDOWN );
	CHECK( s.HandleServerMessage( &cLogin ) );
	CHECK( s.HandleServerMessage( &cShutdown ) );
	CHECK_EQ( s.m_nLogins, 1 );
	CHECK_EQ( s.m_nShutdowns, 1 );
	CHECK_EQ( s.m_nQuits, 0 );				/* a broadcast doesn't end it */
}

static ServerArgs parse( const char *a, const char *b = NULL, const char *c = NULL )
{
	char *argv[5] = { const_cast<char *>( "server" ), const_cast<char *>( a ), const_cast<char *>( b ), const_cast<char *>( c ), NULL };
	int argc = 1 + ( a != NULL ) + ( b != NULL ) + ( c != NULL );
	return server_parse_args( argc, argv );
}

TEST( server_parse_args )
{
	ServerArgs a = parse( NULL );
	CHECK( !a.m_bStandalone && a.m_cConfigPath.empty() && !a.m_bError );
	a = parse( "--standalone" );
	CHECK( a.m_bStandalone && !a.m_bError );
	a = parse( "--config", "/tmp/x.cfg", "--standalone" );
	CHECK_EQ( a.m_cConfigPath, "/tmp/x.cfg" );
	CHECK( a.m_bStandalone && !a.m_bError );
	a = parse( "--config=/tmp/y.cfg" );
	CHECK_EQ( a.m_cConfigPath, "/tmp/y.cfg" );
	a = parse( "--config" );
	CHECK( a.m_bError );
	a = parse( "--config=" );
	CHECK( a.m_bError );
	a = parse( "--verbose" );
	CHECK( a.m_bError );
	CHECK_EQ( a.m_cError, "unknown option --verbose" );
	a = parse( "plain-argument" );			/* left for the server */
	CHECK( !a.m_bError );
}

/* ---------------------------------------------------------------------- */
/* User servers (PER_USER)                                                 */

TEST( servercore_per_user_names )
{
	CHECK_EQ( ServerCore::MakeLooperName( "notify", ServerCore::SYSTEM, 100 ), "notify" );
	CHECK_EQ( ServerCore::MakeLooperName( "notify", ServerCore::PER_USER, 100 ), "notify:100" );
	CHECK_EQ( ServerCore::MakeLooperName( "notify", ServerCore::PER_USER, 0 ), "notify:0" );

	FakeServer cSystem( "notify" );
	CHECK( cSystem.GetScope() == ServerCore::SYSTEM );
	CHECK_EQ( cSystem.GetOwnerUid(), -1 );
	CHECK_EQ( cSystem.GetPortName(), "l:notify" );

	FakeServer cUser( "notify", ServerCore::PER_USER, 1000 );
	CHECK( cUser.GetScope() == ServerCore::PER_USER );
	CHECK_EQ( cUser.GetOwnerUid(), 1000 );
	CHECK_EQ( cUser.GetPortName(), "l:notify:1000" );
	CHECK_EQ( cUser.GetServerName(), "notify" );	/* the name stays plain */

	/* the same as SERVER_USER_PORT_FORMAT, which os::ServerLink uses */
	char zPort[64];
	snprintf( zPort, sizeof( zPort ), SERVER_USER_PORT_FORMAT, "notify", 1000 );
	CHECK_EQ( cUser.GetPortName(), std::string( zPort ) );
}

TEST( servercore_per_user_config_in_home )
{
	const char *pzOld = getenv( "HOME" );
	std::string cOld = pzOld != NULL ? pzOld : "";

	setenv( "HOME", "/home/rick", 1 );
	FakeServer cUser( "notify", ServerCore::PER_USER, 1000 );
	CHECK_EQ( cUser.GetConfigPath(), "/home/rick/Settings/notify" );
	FakeServer cSystem( "notify" );
	CHECK_EQ( cSystem.GetConfigPath(), "/system/config/notify" );

	/* no HOME: the system file */
	unsetenv( "HOME" );
	FakeServer cNoHome( "notify", ServerCore::PER_USER, 1000 );
	CHECK_EQ( cNoHome.GetConfigPath(), "/system/config/notify" );

	/* --config wins */
	setenv( "HOME", "/home/rick", 1 );
	ServerArgs cArgs;
	cArgs.m_cConfigPath = "/tmp/n.cfg";
	ServerCore::SetArgs( cArgs );
	FakeServer cGiven( "notify", ServerCore::PER_USER, 1000 );
	CHECK_EQ( cGiven.GetConfigPath(), "/tmp/n.cfg" );
	ServerCore::SetArgs( ServerArgs() );

	if( pzOld != NULL )
		setenv( "HOME", cOld.c_str(), 1 );
	else
		unsetenv( "HOME" );
}

TEST( servercore_per_user_under_init_needs_its_own_pid )
{
	char zPid[16];
	snprintf( zPid, sizeof( zPid ), "%d", (int)getpid() );

	/* Started from the session: dlogin's INIT_SERVICE, dlogin's pid */
	setenv( INIT_SERVICE_ENV, "dlogin", 1 );
	setenv( INIT_SERVICE_PID_ENV, "1", 1 );
	FakeServer cUser( "notify", ServerCore::PER_USER, 1000 );
	CHECK( !cUser.IsUnderInit() );
	FakeServer cSystem( "notify" );
	CHECK( cSystem.IsUnderInit() );			/* unchanged for system servers */

	/* no INIT_SERVICE_PID at all */
	unsetenv( INIT_SERVICE_PID_ENV );
	CHECK( !cUser.IsUnderInit() );

	/* init started this very process */
	setenv( INIT_SERVICE_PID_ENV, zPid, 1 );
	CHECK( cUser.IsUnderInit() );

	unsetenv( INIT_SERVICE_ENV );
	unsetenv( INIT_SERVICE_PID_ENV );
	CHECK( !cUser.IsUnderInit() );
}
