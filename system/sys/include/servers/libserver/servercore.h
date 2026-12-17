/** \file servers/libserver/servercore.h
 *  \brief os::ServerCore: init's control messages, the config file and the
 *  hooks every server shares.
 *  \ingroup libserver
 *
 *  libserver: os::ServerCore, what every Syllable server does the same way,
 *  whatever its base class.  os::Server (an os::Looper, <servers/libserver/
 *  server.h>) and os::GuiServer (an os::Application,
 *  <servers/libserver/guiserver.h>) both hand every message to it first, so
 *  a server answers init's control messages without code of its own:
 *
 *  | Message | What ServerCore does |
 *  |---|---|
 *  | M_SERVER_PING | replied to at once, from the looper thread |
 *  | M_SERVER_QUIT | SaveState(), exit 0 |
 *  | M_SERVER_RESTART | SaveState(), exit SERVER_EXIT_RESTART (init starts it again at once); not under init (--standalone, or run by hand): exit 0 |
 *  | M_SERVER_LOAD_DEFAULT_CONFIG | read the config file again (ConfigLoaded()) |
 *  | M_SERVER_SAVE_DEFAULT_CONFIG | write GetConfig() to the config file |
 *  | M_SERVER_LOAD_USER_CONFIG, M_SERVER_SAVE_USER_CONFIG | "uid", "gid" (int32), "user", "home" (string) -> LoadUserConfig() / SaveUserConfig() |
 *  | M_SYSTEM_LOGIN | SystemLogin() |
 *  | M_SYSTEM_SHUTDOWN | SystemShutdown() |
 *
 *  A request sent with a reply port gets a reply with the same code and
 *  "error" (int32, 0 or a negative errno).
 *
 *  The config file is `/system/config/<server name>`, or the --config FILE the
 *  server was started with.  It is loaded (if it exists) before Init().  A
 *  user server (PER_USER) reads `$HOME/Settings/<server name>` instead.
 *
 *  This part has no Looper in it, so the unit tests build it on the host.
 *
 *  \sa \ref server_lifecycle
 */
#ifndef __F_SERVERS_LIBSERVER_SERVERCORE_H__
#define __F_SERVERS_LIBSERVER_SERVERCORE_H__

#include <string>
#include <atheos/types.h>
#include <servers/libserver/config.h>

namespace os
{

class Message;

/** Exit with this code to ask init to restart the server at once (no delay)
 *  \ingroup libserver */
enum { SERVER_EXIT_RESTART = 75 };

/** Where the servers' default config files are
 *  \ingroup libserver */
#define SERVER_CONFIG_DIR	"/system/config"

/** What SERVER_MAIN() found on the command line
 *  \ingroup libserver */
struct ServerArgs
{
	ServerArgs() : m_bStandalone( false ), m_bError( false ) {}
	bool m_bStandalone;			/**< --standalone: don't tell init, not under init */
	std::string m_cConfigPath;	/**< --config FILE ("" : the default) */
	bool m_bError;				/**< an option it didn't know, or --config with no file */
	std::string m_cError;		/**< what was wrong, for the usage message */
};

/** Parses --standalone and --config FILE (also --config=FILE).  Other
 *  arguments that don't start with "--" are left for the server.
 *  \ingroup libserver */
ServerArgs server_parse_args( int argc, char **argv );

/** The user M_SERVER_LOAD_USER_CONFIG and M_SERVER_SAVE_USER_CONFIG are about
 *  \ingroup libserver */
struct ServerUser
{
	ServerUser() : m_nUid( -1 ), m_nGid( -1 ) {}
	int m_nUid;				/**< -1: none yet */
	int m_nGid;				/**< -1: none yet */
	std::string m_cUser;	/**< the login name */
	std::string m_cHome;	/**< the home directory */
};

/** What every Syllable server does the same way, whatever its base class.
 *  \ingroup libserver
 *  \par Description:
 *	os::Server and os::GuiServer hand every message to
 *	HandleServerMessage() first; it answers init's control messages (the
 *	table in <servers/libserver/servercore.h>) and calls the hooks below.
 *	A server overrides the hooks it needs, and never sees those messages.
 *
 *	The hooks run on the server's looper thread.
 *  \sa os::Server, os::GuiServer, \ref server_lifecycle, \ref init_protocol
 */
class ServerCore
{
public:
	/** Who a server is for.
	 *  - SYSTEM: one for the whole machine, started by init; port "l:<name>".
	 *  - PER_USER: a user server (Section 2.15), one per logged-in user, run
	 *    as that user; port "l:<name>:<uid>", config $HOME/Settings/<name>.
	 *    os::ServerLink( name, service, ServerLink::PER_USER ) finds it. */
	enum Scope { SYSTEM = 0, PER_USER = 1 };

	/** \param cName the server's name (the port is "l:<name>", or
	 *  "l:<name>:<uid>" for PER_USER)
	 *  \param eScope SYSTEM or PER_USER
	 *  \param nUid PER_USER: the user it is for (os::Server passes getuid()) */
	ServerCore( const std::string &cName, Scope eScope = SYSTEM, int nUid = -1 );
	virtual ~ServerCore();

	/** The looper name that gives the port: "<name>", or "<name>:<uid>" for
	 *  PER_USER (os::Server and os::GuiServer name their looper with it) */
	static std::string MakeLooperName( const std::string &cName, Scope eScope, int nUid );

	/** \name Hooks
	 *  Override these; the defaults do nothing and return 0. */
	/** @{ */
	/** Called once before the port is public; an error makes the program
	 *  exit 1 (init restarts it as its service file says). */
	virtual status_t Init();
	/** Before the server exits on M_SERVER_QUIT and M_SERVER_RESTART */
	virtual void SaveState();
	/** After M_SERVER_LOAD_DEFAULT_CONFIG read the file again */
	virtual void ConfigLoaded();
	/** The user's settings: load them when a user logs in.  GetUser() has
	 *  the uid and gid as well. */
	virtual status_t LoadUserConfig( const std::string &cUser, const std::string &cHome );
	/** Save the user's settings, before the user logs out (and at shutdown) */
	virtual status_t SaveUserConfig( const std::string &cUser, const std::string &cHome );
	/** The M_SYSTEM_LOGIN broadcast; nothing by default.  pcMessage is the broadcast. */
	virtual void SystemLogin( Message *pcMessage );
	/** The M_SYSTEM_SHUTDOWN notice init sends on ("action": INIT_SHUTDOWN_*);
	 *  nothing by default.  M_SERVER_QUIT follows for a power off or reboot. */
	virtual void SystemShutdown( Message *pcMessage );
	/** A client process has gone (for the client list, which isn't there yet:
	 *  nothing calls it so far) */
	virtual void ClientDied( proc_id hProcess );
	/** @} */

	/** Handles the messages above.  Returns false for any other message. */
	bool HandleServerMessage( Message *pcMessage );

	/** Asks the server to exit with this status, after the message being
	 *  handled (0: done, SERVER_EXIT_RESTART: init restarts it at once).
	 *  Doesn't call SaveState(). */
	void Exit( int nStatus );
	bool IsQuitting() const { return m_bQuitting; }
	int GetExitStatus() const { return m_nExitStatus; }
	/** The status the last Exit() asked for (server_main() reads it after
	 *  the server object is gone: os::Application deletes itself) */
	static int GetLastExitStatus();

	const std::string &GetServerName() const { return m_cName; }
	Scope GetScope() const { return m_eScope; }
	/** PER_USER: the uid it serves; SYSTEM: -1 */
	int GetOwnerUid() const { return m_nOwnerUid; }
	/** The public port's name: "l:<name>", or "l:<name>:<uid>" */
	std::string GetPortName() const { return "l:" + MakeLooperName( m_cName, m_eScope, m_nOwnerUid ); }
	/** True when init started it and it wasn't told --standalone.  A
	 *  PER_USER server also needs INIT_SERVICE_PID to be its own pid: a user
	 *  server started from the session inherits the desktop's INIT_SERVICE, and
	 *  must not report to its supervisor as the desktop. */
	bool IsUnderInit() const;
	bool IsStandalone() const { return m_bStandalone; }
	void SetStandalone( bool bStandalone ) { m_bStandalone = bStandalone; }

	ServerConfig &GetConfig() { return m_cConfig; }
	const std::string &GetConfigPath() const { return m_cConfigPath; }
	void SetConfigPath( const std::string &cPath ) { m_cConfigPath = cPath; }
	/** Reads the config file into a fresh GetConfig() (a missing file: an
	 *  empty config and 0) */
	status_t LoadDefaultConfig();
	/** Writes GetConfig() to the config file */
	status_t SaveDefaultConfig();

	/** The last user M_SERVER_LOAD/SAVE_USER_CONFIG named */
	const ServerUser &GetUser() const { return m_cUser; }

	/** The arguments SERVER_MAIN() parsed; servers made by it start with them */
	static void SetArgs( const ServerArgs &cArgs );
	static const ServerArgs &GetArgs();

protected:
	/** How the server's looper stops: os::Server and os::GuiServer post M_QUIT
	 *  to themselves (OkToQuit() then says yes) */
	virtual void QuitLooper() = 0;
	/** A log line ("<name>: ...") on stdout (init's pipe: info) */
	void Log( const char *pzFormat, ... );

private:
	void Reply( Message *pcMessage, status_t nError );

	std::string m_cName;
	Scope m_eScope;
	int m_nOwnerUid;
	std::string m_cConfigPath;
	ServerConfig m_cConfig;
	ServerUser m_cUser;
	bool m_bStandalone;
	bool m_bQuitting;
	int m_nExitStatus;
};

}

#endif /* __F_SERVERS_LIBSERVER_SERVERCORE_H__ */
