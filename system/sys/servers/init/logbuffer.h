/*
 *  init_server: the log records init keeps, and what it has sent
 *  syslogserver (design doc Section 2.9, "Before syslogserver is up, and if
 *  it dies").
 *
 *  Every line a service writes on its stdout or stderr pipe, and every line
 *  of init's own, becomes a record with a number (seq, from 1, in the order
 *  they came) and goes into its tag's ring: the last 64 KB of each service,
 *  whatever happens, for `service log` and the Services app.
 *
 *  Delivery: while syslogserver is up, records go to it in seq order,
 *  batched (NextBatch(), Sent()); it acknowledges what it has written
 *  (Acked()).  When it dies or is stopped (ServerDown()) nothing more is
 *  sent; when it is back (ServerUp()) everything after the last
 *  acknowledgement is sent again, those sent before flagged as a replay so
 *  syslogserver skips what it had already written: no gap, no duplicates.
 *  Records that fell out of their ring before syslogserver got them are
 *  counted (GetLost()).
 *
 *  Plain data and no system calls: the unit tests build it on the host.
 *  init_server.cpp holds the lock around it.
 */
#ifndef __F_INIT_LOGBUFFER_H__
#define __F_INIT_LOGBUFFER_H__

#include <string>
#include <vector>
#include <deque>
#include <map>
#include <servers/libserver/log.h>

class LogBuffer
{
public:
	/* nPerTag: the bytes each tag's ring holds (a record counts its text,
	   its tag and RECORD_OVERHEAD) */
	LogBuffer( size_t nPerTag = 65536 );

	enum { RECORD_OVERHEAD = 48 };
	static size_t RecordSize( const os::LogRecord &cRecord );

	/* Numbers the record (cRecord.m_nSeq) and keeps it; the oldest of its
	   tag go when the ring is full */
	int64 Add( os::LogRecord &cRecord );

	/* A tag's records (cTag "": every tag's), oldest first: those after
	   nAfter, or with nTail > 0 the last nTail of them, as many as fit in
	   nMaxBytes (RecordSize()); *pbMore: more after the last one returned */
	std::vector<os::LogRecord> Get( const std::string &cTag, int64 nAfter, int nTail, size_t nMaxBytes,
									bool *pbMore ) const;
	bool HasTag( const std::string &cTag ) const;
	std::vector<std::string> GetTags() const;

	/* Delivery */
	void ServerUp();
	void ServerDown();
	bool IsServerUp() const { return m_bUp; }
	void Acked( int64 nSeq );
	/* What to send next (records after the last sent, every tag, in seq
	   order, at most nMaxBytes), and whether it is a replay; empty when
	   syslogserver isn't up or has everything */
	std::vector<os::LogRecord> NextBatch( size_t nMaxBytes, bool *pbReplay );
	void Sent( int64 nSeq );
	/* What syslogserver hasn't acknowledged (for init to write itself at the
	   very end of a shutdown, after syslogserver has stopped) */
	std::vector<os::LogRecord> Unacked() const;

	int64 GetLastSeq() const { return m_nSeq; }
	int64 GetAcked() const { return m_nAcked; }
	int64 GetSent() const { return m_nSent; }
	int64 GetLost() const { return m_nLost; }
	int64 GetReplayUntil() const { return m_nReplayUntil; }

private:
	typedef std::deque<os::LogRecord> Ring;
	/* The records of every tag with seq > nAfter, in seq order, at most
	   nMaxBytes (at least one) */
	std::vector<os::LogRecord> After( int64 nAfter, size_t nMaxBytes, bool *pbMore ) const;

	size_t m_nPerTag;
	std::map<std::string, Ring> m_cRings;
	std::map<std::string, size_t> m_cBytes;
	int64 m_nSeq;				/* the last number given */
	int64 m_nAcked;				/* syslogserver has written up to here */
	int64 m_nSent;				/* sent up to here (since it was last up) */
	int64 m_nReplayUntil;		/* sent before it last went down: a replay when sent again */
	int64 m_nLost;
	bool m_bUp;
};

#endif /* __F_INIT_LOGBUFFER_H__ */
