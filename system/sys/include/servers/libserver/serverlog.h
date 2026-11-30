/*
 *  libserver: os::ServerLog, a server's line in the system log.
 *
 *      os::ServerLog::Log( SYSLOG_ERR, "can't open %s: %s", pzPath, strerror( errno ) );
 *
 *      os::Message cFields;
 *      cFields.AddString( "device", "/dev/audio/hda" );
 *      os::ServerLog::LogFields( SYSLOG_WARNING, &cFields, "no audio device found" );
 *
 *  Each call sends one SYSLOG_WRITE (<servers/libserver/log.h>) to
 *  syslogserver (l:syslog_server): the level, the server's tag (its init
 *  service name; SetTag() changes it), the pid and uid, the text and the
 *  extra fields (strings, written as key=value).  It never waits: when
 *  syslogserver isn't up or its port is full, the line goes to stderr
 *  instead (under init that is init's log pipe, which gets it to
 *  syslogserver later, with the level: "<3>text").
 *
 *  A plain printf() or fprintf( stderr ) reaches the log too, through init's
 *  pipes (stdout at info, stderr at warning); ServerLog adds the level and
 *  the fields, and doesn't depend on init.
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

class ServerLog
{
public:
	/* The tag records go out with: by default the INIT_SERVICE name init
	   gives the server, else what SERVER_MAIN() sets (the server's name),
	   else "server" */
	static void SetTag( const std::string &cTag );
	static std::string GetTag();

	static void Log( int nLevel, const char *pzFormat, ... ) __attribute__ ((format (printf, 2, 3)));
	/* pcFields: a message of string fields, or NULL */
	static void LogFields( int nLevel, const Message *pcFields, const char *pzFormat, ... )
		__attribute__ ((format (printf, 3, 4)));
	static void VLog( int nLevel, const Message *pcFields, const char *pzFormat, va_list hArgs );

	/* The text as it is.  Returns 0 when syslogserver got it, 1 when it
	   went to stderr instead. */
	static int Write( int nLevel, const std::string &cText, const Message *pcFields = NULL );
};

}

#endif /* __F_SERVERS_LIBSERVER_SERVERLOG_H__ */
