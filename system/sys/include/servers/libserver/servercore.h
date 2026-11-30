/*
 *  libserver: os::ServerCore, what every Syllable server does the same way,
 *  whatever its base class.  os::Server (an os::Looper, <servers/libserver/
 *  server.h>) and os::GuiServer (an os::Application,
 *  <servers/libserver/guiserver.h>) both hand every message to it first, so
 *  a server answers init's control messages without code of its own:
 *
 *    M_SERVER_PING                  replied to at once, from the looper thread
 *    M_SERVER_QUIT                  SaveState(), exit 0
 *    M_SERVER_RESTART               SaveState(), exit SERVER_EXIT_RESTART (init
 *                                   starts it again at once); not under init
 *                                   (--standalone, or run by hand): exit 0
 *    M_SERVER_LOAD_DEFAULT_CONFIG   read the config file again (ConfigLoaded())
 *    M_SERVER_SAVE_DEFAULT_CONFIG   write GetConfig() to the config file
 *    M_SERVER_LOAD_USER_CONFIG      "uid", "gid" (int32), "user", "home"
 *    M_SERVER_SAVE_USER_CONFIG      (string) -> LoadUserConfig() / SaveUserConfig()
 *    M_SYSTEM_LOGIN                 SystemLogin()
 *    M_SYSTEM_SHUTDOWN              SystemShutdown()
 *
 *  A request sent with a reply port gets a reply with the same code and
 *  "error" (int32, 0 or a negative errno).
 *
 *  The config file is /system/config/<server name>, or the --config FILE the
 *  server was started with.  It is loaded (if it exists) before Init().
 *
 *  This part has no Looper in it, so the unit tests build it on the host.
 */
#ifndef __F_SERVERS_LIBSERVER_SERVERCORE_H__
#define __F_SERVERS_LIBSERVER_SERVERCORE_H__

#include <string>
#include <atheos/types.h>
#include <servers/libserver/config.h>

namespace os
{

class Message;

/* Exit with this code to ask init to restart the server at once (no delay) */
enum { SERVER_EXIT_RESTART = 75 };

/* Where the servers' default config files are */
#define SERVER_CONFIG_DIR	"/system/config"

/* What SERVER_MAIN() found on the command line */
struct ServerArgs
{
	ServerArgs() : m_bStandalone( false ), m_bError( false ) {}
	bool m_bStandalone;			/* --standalone: don't tell init, not under init */
	std::string m_cConfigPath;	/* --config FILE ("" : the default) */
	bool m_bError;				/* an option it didn't know, or --config with no file */
	std::string m_cError;
};

/* Parses --standalone and --config FILE (also --config=FILE).  Other
   arguments that don't start with "--" are left for the server. */
ServerArgs server_parse_args( int argc, char **argv );

/* The user M_SERVER_LOAD_USER_CONFIG and M_SERVER_SAVE_USER_CONFIG are about */
struct ServerUser
{
	ServerUser() : m_nUid( -1 ), m_nGid( -1 ) {}
	int m_nUid, m_nGid;
	std::string m_cUser, m_cHome;
};

class ServerCore
{
public:
	/* cName: the server's name (its looper's: the port is "l:<name>") */
	ServerCore( const std::string &cName );
	virtual ~ServerCore();

	/* Hooks.  Init(): called once before the port is public; an error makes
	   the program exit 1 (init restarts it as its service file says). */
	virtual status_t Init();
	/* Before the server exits on M_SERVER_QUIT and M_SERVER_RESTART */
	virtual void SaveState();
	/* After M_SERVER_LOAD_DEFAULT_CONFIG read the file again */
	virtual void ConfigLoaded();
	/* The user's settings: load them when a user logs in, save them before
	   the user logs out.  GetUser() has the uid and gid as well. */
	virtual status_t LoadUserConfig( const std::string &cUser, const std::string &cHome );
	virtual status_t SaveUserConfig( const std::string &cUser, const std::string &cHome );
	/* Broadcasts; nothing by default.  pcMessage is the broadcast. */
	virtual void SystemLogin( Message *pcMessage );
	virtual void SystemShutdown( Message *pcMessage );
	/* A client process has gone (for the client list, which isn't there yet:
	   nothing calls it so far) */
	virtual void ClientDied( proc_id hProcess );

	/* Handles the messages above.  Returns false for any other message. */
	bool HandleServerMessage( Message *pcMessage );

	/* Asks the server to exit with this status, after the message being
	   handled (0: done, SERVER_EXIT_RESTART: init restarts it at once).
	   Doesn't call SaveState(). */
	void Exit( int nStatus );
	bool IsQuitting() const { return m_bQuitting; }
	int GetExitStatus() const { return m_nExitStatus; }
	/* The status the last Exit() asked for (server_main() reads it after
	   the server object is gone: os::Application deletes itself) */
	static int GetLastExitStatus();

	const std::string &GetServerName() const { return m_cName; }
	/* True when init started it and it wasn't told --standalone */
	bool IsUnderInit() const;
	bool IsStandalone() const { return m_bStandalone; }
	void SetStandalone( bool bStandalone ) { m_bStandalone = bStandalone; }

	ServerConfig &GetConfig() { return m_cConfig; }
	const std::string &GetConfigPath() const { return m_cConfigPath; }
	void SetConfigPath( const std::string &cPath ) { m_cConfigPath = cPath; }
	/* Reads the config file into a fresh GetConfig() (a missing file: an
	   empty config and 0) / writes GetConfig() to it */
	status_t LoadDefaultConfig();
	status_t SaveDefaultConfig();

	/* The last user M_SERVER_LOAD/SAVE_USER_CONFIG named */
	const ServerUser &GetUser() const { return m_cUser; }

	/* The arguments SERVER_MAIN() parsed; servers made by it start with them */
	static void SetArgs( const ServerArgs &cArgs );
	static const ServerArgs &GetArgs();

protected:
	/* How the server's looper stops: os::Server and os::GuiServer post M_QUIT
	   to themselves (OkToQuit() then says yes) */
	virtual void QuitLooper() = 0;
	/* A log line ("<name>: ...") on stdout */
	void Log( const char *pzFormat, ... );

private:
	void Reply( Message *pcMessage, status_t nError );

	std::string m_cName;
	std::string m_cConfigPath;
	ServerConfig m_cConfig;
	ServerUser m_cUser;
	bool m_bStandalone;
	bool m_bQuitting;
	int m_nExitStatus;
};

}

#endif /* __F_SERVERS_LIBSERVER_SERVERCORE_H__ */
