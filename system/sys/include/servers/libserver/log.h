/*
 *  libserver: the system log (design doc Section 2.9): syslogserver's
 *  protocol, the record and its one-line format, and the small decisions
 *  init, syslogserver, the service and log commands and the unit tests share
 *  (levels, --since, tag to file name, rotation, the replay's duplicate
 *  check).  No Looper and no messages here, so init's unit tests build it on
 *  the host.
 *
 *  Where lines come from:
 *    - a service's stdout and stderr: pipes init reads; stdout at info,
 *      stderr at warning, or the level a line starts with ("<3>text": err,
 *      as the kernel's printk and systemd do).  Tag and pid are init's.
 *    - os::ServerLog (<servers/libserver/serverlog.h>) and syslog()
 *      (libsyslog): SYSLOG_WRITE to l:syslog_server.  The tag and pid are
 *      the sender's claim (the kernel doesn't say who sent a message, design
 *      doc Section 2.12 item 5).
 *    - the kernel log: syslogserver reads it (debug port 8, what dbterm 8
 *      did), tag "kernel".
 *
 *  Where they go (syslogserver, under /var/log):
 *      system.log               everything
 *      services/<tag>.log       one file per tag (log_tag_path())
 *      kernel.log               the kernel's lines (/var/log/kernel links to it)
 *  each rotated at max_size (system.log.1 ... system.log.<keep>).
 *
 *  The line (log_format_line()):
 *      2026-11-08 15:41:53.120 mediaserver[23] warning: no audio device found
 *  A record whose tag and pid only the sender vouches for, and that doesn't
 *  match a service init runs, has "?" after the pid: inetd[77]? info: ...
 *  The uid (when not 0) and extra fields follow the text: " [uid=100 k=v]".
 */
#ifndef __F_SERVERS_LIBSERVER_LOG_H__
#define __F_SERVERS_LIBSERVER_LOG_H__

#include <string>
#include <vector>
#include <utility>
#include <atheos/types.h>

/* syslogserver's looper name and public port */
#define SYSLOG_SERVER_NAME		"syslog_server"
#define SYSLOG_SERVER_PORT		"l:syslog_server"
/* Its service (and tag) */
#define SYSLOG_SERVICE			"syslogserver"
#define SYSLOG_DIR				"/var/log"
#define SYSLOG_CONFIG_FILE		"/system/config/syslogserver"
/* Set by init in syslogserver's environment only: the number init's
   SYSLOG_WRITE_BATCH carries in "token", so syslogserver knows those
   records are init's (their tags and pids init's own) */
#define SYSLOG_INIT_TOKEN_ENV	"SYSLOG_INIT_TOKEN"

/* The messages.  Every one fits in 8 KB (os::Looper reads messages into an
   8 KB buffer, and a bigger one is lost): texts are cut at
   SYSLOG_MAX_TEXT bytes, batches at SYSLOG_MAX_BATCH bytes of text. */
enum
{
	/* One record, to l:syslog_server, no reply: "level" (int32, 0-7),
	   "tag", "text" (strings); optional "pid", "uid" (int32, default:
	   unknown, 0), "time" (int64, get_real_time(); default: when it
	   arrived), "fields" (a message of strings: kept as key=value) */
	SYSLOG_WRITE = 2000000400,
	/* init's records (its pipes and its own lines), to l:syslog_server:
	   "token" (int64), "replay" (bool: sent again after syslogserver
	   restarted), and per record "seq", "time" (int64), "level", "pid",
	   "uid" (int32), "tag", "text" (strings) */
	SYSLOG_WRITE_BATCH,
	/* syslogserver to l:init_server, no reply: "seq" (int64), the last
	   init record it has written (and flushed) */
	SYSLOG_ACK,
	/* To l:syslog_server, with a reply: "records", "kernel_lines",
	   "syncs", "rotations", "replayed", "duplicates", "claimed",
	   "unconfirmed", "too_big" (int64 counters since it started), "pid" */
	SYSLOG_STATUS
};

enum syslog_limit
{
	SYSLOG_MAX_TEXT = 2048,
	SYSLOG_MAX_BATCH = 6000,
	SYSLOG_MAX_TAG = 64
};

/* syslog's eight levels (the same numbers as <syslog.h>'s LOG_*) */
enum syslog_level
{
	SYSLOG_EMERG = 0, SYSLOG_ALERT, SYSLOG_CRIT, SYSLOG_ERR,
	SYSLOG_WARNING, SYSLOG_NOTICE, SYSLOG_INFO, SYSLOG_DEBUG
};

namespace os
{

struct LogRecord
{
	LogRecord() : m_nSeq( 0 ), m_nTime( 0 ), m_nLevel( SYSLOG_INFO ), m_nPid( -1 ), m_nUid( 0 ), m_bUnconfirmed( false ) {}
	int64 m_nSeq;					/* init's number for it (0: not init's) */
	bigtime_t m_nTime;				/* get_real_time(): microseconds since 1970 */
	int m_nLevel;
	std::string m_cTag;
	int m_nPid;						/* -1: not known */
	int m_nUid;
	std::string m_cText;
	bool m_bUnconfirmed;			/* claimed over the port, and init's records don't back it */
	std::vector<std::pair<std::string, std::string> > m_cFields;
};

/* "emerg" ... "debug"; "level<N>" for anything else */
const char *log_level_name( int nLevel );
/* A level's name (emerg, alert, crit, err, warning, notice, info, debug,
   and error, warn, critical, panic, emergency), or 0-7.  -1: none of them. */
int log_parse_level( const std::string &cName );

/* A tag as it goes into a line: at most SYSLOG_MAX_TAG bytes, no spaces,
   brackets or control characters ("_" instead); "" becomes "unknown" */
std::string log_clean_tag( const std::string &cTag );

/* The text of a pipe line, and its level: "<N>" at the start (N 0-7) sets
   the level and is taken off; otherwise nDefault.  A "\r" at the end goes. */
std::string log_line_level( const std::string &cLine, int nDefault, int *pnLevel );

/* "2026-11-08 15:41:53.120" (local time) */
std::string log_format_time( bigtime_t nRealTime );

/* The record as lines, each ending in "\n": one, or one per line of a text
   with newlines in it (each with the same time, tag and level) */
std::string log_format_line( const LogRecord &cRecord );

/* A line of a log file, taken apart: false if it isn't one */
struct LogLine
{
	std::string m_cTime;			/* "2026-11-08 15:41:53.120" */
	std::string m_cTag;
	int m_nPid;
	bool m_bUnconfirmed;
	int m_nLevel;
	std::string m_cText;
};
bool log_parse_line( const std::string &cLine, LogLine *psLine );

/* Where a tag's own file is, under SYSLOG_DIR: "kernel" -> "kernel.log";
   "mediaserver" -> "services/mediaserver.log"; a tag with "/" is a folder
   per part ("unix/sshd" -> "services/unix/sshd.log").  Each part keeps
   letters, digits, ".", "-", "_" and "@" (anything else: "_"), at most 64
   bytes; an empty part, or one of dots only, becomes "_". */
std::string log_tag_path( const std::string &cTag );

/* "1048576", "64K", "1M", "2G" (also "64k", "1MB"): bytes, or -1 */
long long log_parse_size( const std::string &cSize );

/* --since: "30s", "10m", "1h", "2d" (before nNow), "YYYY-MM-DD",
   "YYYY-MM-DD HH:MM[:SS]", "HH:MM[:SS]" (today).  *pcFrom: the earliest
   line time to show, in log_format_time()'s format (lines compare as
   strings).  False for anything else. */
bool log_parse_since( const std::string &cSince, bigtime_t nNow, std::string *pcFrom );

/* Does a line's tag match --tag cPattern: the same, or cPattern ends in
   "/" (or "/" and a star) and the tag is under it ("unix/" matches "unix/sshd") */
bool log_tag_matches( const std::string &cTag, const std::string &cPattern );

/* The renames that rotate cPath, keeping nKeep old copies, in the order to
   do them: (from, to), with to "" meaning delete.  nKeep 0: delete cPath. */
std::vector<std::pair<std::string, std::string> > log_rotation_plan( const std::string &cPath, int nKeep );
/* Does them (missing files are skipped).  0, or -errno of the first rename
   that failed. */
int log_rotate( const std::string &cPath, int nKeep );

/* The replay's duplicate check.  cWritten: the last lines of system.log as
   syslogserver found them when it started; cReplay: the lines of the records
   init sends again after a restart, in order.  syslogserver had written a
   first part of them before it died (in order, other lines in between):
   returns how many of cReplay, from the first, are already in cWritten
   after nFrom (and moves nFrom past the last one found), so they aren't
   written twice. */
size_t log_already_written( const std::vector<std::string> &cWritten, const std::vector<std::string> &cReplay, size_t *pnFrom );

/* A line of the kernel log that init wrote (its own "PYRO-INIT: " and
   "init_server: " lines, and a service's line it copied there,
   "tag[pid]: text"): init sends those as records itself, so syslogserver
   leaves them out of the kernel's */
bool log_is_init_echo( const std::string &cLine );
/* A kernel log line without the date and time the kernel puts in front of
   each line ("2026-12-05 17:58:07.123 "); a line without one comes back as
   it is */
std::string log_strip_uptime( const std::string &cLine );
/* How init copies a service's line into the kernel log */
std::string log_init_echo( const std::string &cTag, int nPid, const std::string &cText );

/* The level of a kernel log line: "Error:" err, "Warning:" warning,
   "Debug:" debug, "Panic"/"Invalid pagefault"/"Killed by signal" crit,
   else info */
int log_kernel_level( const std::string &cLine );
/* The same for a line's own text (no "CPU:PROCESS::THREAD : " in front),
   as a C string: it allocates nothing, for dbprintf() (dbprintf.cpp) */
int log_text_level( const char *pzText );

}

#endif /* __F_SERVERS_LIBSERVER_LOG_H__ */
