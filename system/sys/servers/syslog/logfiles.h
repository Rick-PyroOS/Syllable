/*
 *  syslogserver: the log files under one folder (/var/log), each opened
 *  once, appended to with write() (nothing waits in a buffer, so a record
 *  written is in the file even if syslogserver is killed the next moment),
 *  and rotated by size.  Plain POSIX, so init's unit tests build it on the
 *  host.
 */
#ifndef __F_SYSLOG_LOGFILES_H__
#define __F_SYSLOG_LOGFILES_H__

#include <string>
#include <vector>
#include <map>
#include <servers/libserver/log.h>

class LogFiles
{
public:
	LogFiles( const std::string &cDir );
	~LogFiles();

	/* Rotate a file before it would grow past nMaxSize bytes, keeping nKeep
	   old copies (FILE.1 newest ... FILE.<nKeep>) */
	void SetLimits( long long nMaxSize, int nKeep );
	long long GetMaxSize() const { return m_nMaxSize; }
	int GetKeep() const { return m_nKeep; }

	/* The record into system.log and its tag's own file (log_tag_path():
	   services/<tag>.log, or kernel.log for "kernel").  0, or -errno of the
	   first write that failed. */
	int Write( const os::LogRecord &cRecord );
	/* Text (whole lines) to one file, by its path under the folder */
	int Append( const std::string &cRelPath, const std::string &cText );

	/* The last lines of a file (at most nBytes of it; the first, cut-off line
	   left out), without their "\n" */
	std::vector<std::string> Tail( const std::string &cRelPath, size_t nBytes ) const;

	/* Closes every file (they open again when next written) */
	void CloseAll();

	const std::string &GetDir() const { return m_cDir; }
	int GetRotations() const { return m_nRotations; }
	/* What the last failure was ("" if none) */
	const std::string &GetError() const { return m_cError; }

private:
	struct File
	{
		int m_hFd;
		long long m_nSize;
	};
	File *Open( const std::string &cRelPath );
	void Close( const std::string &cRelPath );

	std::string m_cDir;
	long long m_nMaxSize;
	int m_nKeep;
	int m_nRotations;
	std::string m_cError;
	std::map<std::string, File> m_cOpen;
};

#endif /* __F_SYSLOG_LOGFILES_H__ */
