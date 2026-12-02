/*
 *  init_server: logging (design doc Section 2.9).
 *
 *  - Every service with log = syslog (the default) gets a pipe for its
 *    stdout and one for its stderr (MakePipes() before the fork,
 *    ChildSide() in the child, ParentSide() in init).  One reader thread
 *    reads them all with select(); if select() fails on pipes it reads them
 *    in turn every 50 ms instead.  Each line is a record: the service's
 *    name as the tag, the pid init started it with, stdout at info and
 *    stderr at warning (or the "<N>" a line starts with).  A pipe is read
 *    until its last writer has closed it, so the daemons a oneshot leaves
 *    behind (start.sh's) still log under its name.
 *  - init's own lines (the LOG and MARK of init_server.cpp: Own()) are
 *    records too, tag "init".
 *  - Every record is also copied to init's stdout, which the kernel copies
 *    into its log (sh-host, kernel/kernel/init.c), so the serial port shows
 *    everything as before ("tag[pid]: text" for a service's lines).
 *  - Records are kept and sent to syslogserver as logbuffer.h says, with
 *    the token that marks them as init's.  At the very end of a shutdown,
 *    after syslogserver has stopped, WriteUnacked() writes what it didn't
 *    get into the files itself.
 *
 *  Every function may be called from any thread.
 */
#ifndef __F_INIT_INITLOG_H__
#define __F_INIT_INITLOG_H__

#include <stdarg.h>
#include <string>
#include <vector>
#include <sys/types.h>
#include <atheos/types.h>
#include <util/locker.h>
#include <servers/libserver/log.h>
#include "logbuffer.h"

namespace os
{
class Message;
}

class InitLog
{
public:
	static InitLog &Get();

	/* A line of init's own: printed (pzPrefix, then the text) and kept */
	void Own( int nLevel, const char *pzPrefix, const char *pzFormat, va_list hArgs );

	/* Before fork(): two pipes (false: no pipes; the service then logs to
	   init's stdout as before) */
	struct Pipes
	{
		int m_anOut[2];
		int m_anErr[2];
	};
	bool MakePipes( Pipes *psPipes );
	/* In the child, before exec: stdout and stderr to the pipes */
	static void ChildSide( Pipes *psPipes );
	/* In init, after fork(): the write ends closed, the read ends read for
	   cTag (pid nPid) */
	void ParentSide( Pipes *psPipes, const std::string &cTag, pid_t nPid );
	/* fork() failed */
	void ClosePipes( Pipes *psPipes );

	/* Starts the reader thread (once) */
	void Start();

	/* syslogserver: ready on hPort / exited or stopping / acknowledged */
	void ServerUp( port_id hPort );
	void ServerDown();
	void Acked( int64 nSeq );
	/* The token syslogserver gets in SYSLOG_INIT_TOKEN_ENV (as a string) */
	std::string GetToken() const;

	/* Sends what is waiting (init's tick calls it) */
	void Tick();

	/* INIT_GET_LOG (protocol.h): the reply's records */
	void FillReply( os::Message *pcReply, const std::string &cTag, int64 nAfter, int nTail, int nMaxBytes );
	bool HasTag( const std::string &cTag );

	/* At power off: what syslogserver never acknowledged, into the files.
	   Returns how many records. */
	int WriteUnacked();

	/* "select" or "polling" (what the reader uses), for the tests */
	const char *ReaderMode() const { return m_bPolling ? "polling" : "select"; }

private:
	InitLog();
	struct Pipe
	{
		int m_hFd;
		std::string m_cTag;
		int m_nPid;
		int m_nLevel;
		std::string m_cPartial;
		bigtime_t m_nPartialSince;
	};
	static int32 ReaderEntry( void *pData );
	void Reader();
	/* Reads what the pipe has (false: it has ended) */
	bool ReadPipe( Pipe *psPipe );
	void Line( Pipe *psPipe, const std::string &cLine );
	void Add( os::LogRecord &cRecord );
	void SendLocked();

	os::Locker m_cLock;
	LogBuffer m_cBuffer;
	std::vector<Pipe *> m_cPipes;
	int m_anWake[2];
	thread_id m_hReader;
	bool m_bPolling;
	port_id m_hServerPort;
	int64 m_nToken;
	int m_nPid;					/* init's: getpid() on its main thread (Get() is first called there) */
};

#endif /* __F_INIT_INITLOG_H__ */
