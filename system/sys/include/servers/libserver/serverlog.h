/** \file servers/libserver/serverlog.h
 *  \brief os::ServerLog: a line in the system log, with a level and fields.
 *  \ingroup libserver_log
 *
 *  libserver: os::ServerLog, a server's line in the system log.
 *
 *  \code
 *      os::ServerLog::Log( SYSLOG_ERR, "can't open %s: %s", pzPath, strerror( errno ) );
 *
 *      os::Message cFields;
 *      cFields.AddString( "device", "/dev/audio/hda" );
 *      os::ServerLog::LogFields( SYSLOG_WARNING, &cFields, "no audio device found" );
 *  \endcode
 *
 *  Each call sends one SYSLOG_WRITE (<servers/libserver/log.h>) to
 *  syslogserver (l:syslog_server): the level, the tag (GetTag()), the pid
 *  and uid, the text and the extra fields (strings, written as key=value).
 *  It never waits: when syslogserver isn't up or its port is full, the
 *  line goes to stderr instead (under init that is init's log pipe, which
 *  gets it to syslogserver later, with the level: "<3>text").
 *
 *  Applications use it too (system/apps/demos/SyslogDemo shows how): their
 *  tag is "app/<program name>" unless they SetTag() another, and their
 *  lines are marked "?" in the log, as no init service backs the claim.
 *
 *  A plain printf() or fprintf( stderr ) reaches the log too, through init's
 *  pipes (stdout at info, stderr at warning); ServerLog adds the level and
 *  the fields, and doesn't depend on init.
 *
 *  \sa \ref logging
 */
#ifndef __F_SERVERS_LIBSERVER_SERVERLOG_H__
#define __F_SERVERS_LIBSERVER_SERVERLOG_H__

#include <stdarg.h>
#include <string>
#include <atheos/types.h>
#include <servers/libserver/log.h>

namespace os
{

class Message;

/** A line in the system log: a level, printf-style text and optional fields.
 *  \ingroup libserver_log
 *  \par Description:
 *	Static functions only.  Each call sends one SYSLOG_WRITE to
 *	syslogserver and never waits: without syslogserver the line goes to
 *	stderr, init's pipe, and reaches the log later.  Levels are
 *	syslog's (SYSLOG_EMERG ... SYSLOG_DEBUG, <servers/libserver/log.h>).
 *  \sa \ref logging
 */
class ServerLog
{
public:
	/** Sets the tag records go out with.
	 *
	 *  The tag records go out with:
	 *  - a program init started as a service: its service name
	 *    (INIT_SERVICE, when INIT_SERVICE_PID is this program's pid),
	 *    whatever SetTag() says;
	 *  - else what SetTag() set: SERVER_MAIN() sets the server's name, for
	 *    a server run by hand; an application can set its own;
	 *  - else "app/" and the program's name in lower case
	 *    ("app/syslogdemo").  A program a service started (an application
	 *    run from dlogin's session) inherits INIT_SERVICE, but isn't that
	 *    service, so this is its default too. */
	static void SetTag( const std::string &cTag );
	/** The tag records go out with (see SetTag()) */
	static std::string GetTag();

	/** A line at nLevel (SYSLOG_EMERG ... SYSLOG_DEBUG), printf-style */
	static void Log( int nLevel, const char *pzFormat, ... ) __attribute__ ((format (printf, 2, 3)));
	/** A line with extra fields, written as key=value after the text.
	 *  \param nLevel SYSLOG_EMERG ... SYSLOG_DEBUG
	 *  \param pcFields a message of string fields, or NULL
	 *  \param pzFormat printf-style text, and its arguments */
	static void LogFields( int nLevel, const Message *pcFields, const char *pzFormat, ... )
		__attribute__ ((format (printf, 3, 4)));
	/** LogFields() with a va_list */
	static void VLog( int nLevel, const Message *pcFields, const char *pzFormat, va_list hArgs );

	/** The text as it is.
	 *  \return 0 when syslogserver got it, 1 when it went to stderr instead. */
	static int Write( int nLevel, const std::string &cText, const Message *pcFields = NULL );
};

}

#endif /* __F_SERVERS_LIBSERVER_SERVERLOG_H__ */
