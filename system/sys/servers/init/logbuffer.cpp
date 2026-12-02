/*
 *  init_server: the log records and their delivery (see logbuffer.h)
 */
#include <algorithm>
#include "logbuffer.h"

using namespace os;

LogBuffer::LogBuffer( size_t nPerTag )
	: m_nPerTag( nPerTag ), m_nSeq( 0 ), m_nAcked( 0 ), m_nSent( 0 ), m_nReplayUntil( 0 ), m_nLost( 0 ),
	  m_bUp( false )
{
}

size_t LogBuffer::RecordSize( const LogRecord &cRecord )
{
	return cRecord.m_cText.size() + cRecord.m_cTag.size() + RECORD_OVERHEAD;
}

int64 LogBuffer::Add( LogRecord &cRecord )
{
	cRecord.m_nSeq = ++m_nSeq;
	Ring &cRing = m_cRings[cRecord.m_cTag];
	size_t &nBytes = m_cBytes[cRecord.m_cTag];
	cRing.push_back( cRecord );
	nBytes += RecordSize( cRecord );
	while( nBytes > m_nPerTag && cRing.size() > 1 )
	{
		const LogRecord &cOld = cRing.front();
		if( cOld.m_nSeq > m_nAcked )
			m_nLost++;			/* syslogserver never got it */
		nBytes -= RecordSize( cOld );
		cRing.pop_front();
	}
	return m_nSeq;
}

bool LogBuffer::HasTag( const std::string &cTag ) const
{
	return m_cRings.find( cTag ) != m_cRings.end();
}

std::vector<std::string> LogBuffer::GetTags() const
{
	std::vector<std::string> cTags;
	for( std::map<std::string, Ring>::const_iterator i = m_cRings.begin(); i != m_cRings.end(); ++i )
		cTags.push_back( i->first );
	return cTags;
}

static bool seq_less( const LogRecord &a, int64 nSeq )
{
	return a.m_nSeq < nSeq;
}

std::vector<LogRecord> LogBuffer::After( int64 nAfter, size_t nMaxBytes, bool *pbMore ) const
{
	/* A merge of the rings (each in seq order) from nAfter on */
	std::vector<std::pair<Ring::const_iterator, Ring::const_iterator> > cHeads;
	for( std::map<std::string, Ring>::const_iterator i = m_cRings.begin(); i != m_cRings.end(); ++i )
	{
		Ring::const_iterator j = std::lower_bound( i->second.begin(), i->second.end(), nAfter + 1, seq_less );
		if( j != i->second.end() )
			cHeads.push_back( std::make_pair( j, i->second.end() ) );
	}
	std::vector<LogRecord> cOut;
	size_t nBytes = 0;
	*pbMore = false;
	for( ;; )
	{
		int nBest = -1;
		for( size_t i = 0; i < cHeads.size(); i++ )
			if( cHeads[i].first != cHeads[i].second &&
				( nBest < 0 || cHeads[i].first->m_nSeq < cHeads[nBest].first->m_nSeq ) )
				nBest = i;
		if( nBest < 0 )
			break;
		const LogRecord &cNext = *cHeads[nBest].first;
		if( !cOut.empty() && nBytes + RecordSize( cNext ) > nMaxBytes )
		{
			*pbMore = true;
			break;
		}
		cOut.push_back( cNext );
		nBytes += RecordSize( cNext );
		++cHeads[nBest].first;
	}
	return cOut;
}

std::vector<LogRecord> LogBuffer::Get( const std::string &cTag, int64 nAfter, int nTail, size_t nMaxBytes,
									   bool *pbMore ) const
{
	*pbMore = false;
	if( cTag.empty() )
	{
		if( nTail > 0 )
		{
			/* The last nTail records of every tag: find where they start */
			std::vector<int64> cSeqs;
			for( std::map<std::string, Ring>::const_iterator i = m_cRings.begin(); i != m_cRings.end(); ++i )
				for( Ring::const_iterator j = i->second.begin(); j != i->second.end(); ++j )
					cSeqs.push_back( j->m_nSeq );
			std::sort( cSeqs.begin(), cSeqs.end() );
			if( (int)cSeqs.size() > nTail )
				nAfter = std::max( nAfter, cSeqs[cSeqs.size() - nTail] - 1 );
		}
		return After( nAfter, nMaxBytes, pbMore );
	}
	std::vector<LogRecord> cOut;
	std::map<std::string, Ring>::const_iterator i = m_cRings.find( cTag );
	if( i == m_cRings.end() )
		return cOut;
	const Ring &cRing = i->second;
	Ring::const_iterator j = std::lower_bound( cRing.begin(), cRing.end(), nAfter + 1, seq_less );
	if( nTail > 0 && cRing.end() - j > nTail )
		j = cRing.end() - nTail;
	size_t nBytes = 0;
	for( ; j != cRing.end(); ++j )
	{
		if( !cOut.empty() && nBytes + RecordSize( *j ) > nMaxBytes )
		{
			*pbMore = true;
			break;
		}
		cOut.push_back( *j );
		nBytes += RecordSize( *j );
	}
	return cOut;
}

void LogBuffer::ServerUp()
{
	if( m_bUp )
		return;
	m_bUp = true;
	/* Everything it hasn't acknowledged goes again; what had been sent is
	   a replay (it may have written some of it) */
	if( m_nSent > m_nAcked )
		m_nReplayUntil = m_nSent;
	m_nSent = m_nAcked;
}

void LogBuffer::ServerDown()
{
	m_bUp = false;
}

void LogBuffer::Acked( int64 nSeq )
{
	if( nSeq > m_nAcked && nSeq <= m_nSeq )
		m_nAcked = nSeq;
	if( m_nSent < m_nAcked )
		m_nSent = m_nAcked;
}

std::vector<LogRecord> LogBuffer::NextBatch( size_t nMaxBytes, bool *pbReplay )
{
	*pbReplay = false;
	std::vector<LogRecord> cBatch;
	if( !m_bUp || m_nSent >= m_nSeq )
		return cBatch;
	bool bMore;
	cBatch = After( m_nSent, nMaxBytes, &bMore );
	if( cBatch.empty() )
	{
		/* What was after m_nSent has all fallen out of the rings */
		m_nSent = m_nSeq;
		return cBatch;
	}
	*pbReplay = cBatch.front().m_nSeq <= m_nReplayUntil;
	return cBatch;
}

void LogBuffer::Sent( int64 nSeq )
{
	if( nSeq > m_nSent )
		m_nSent = nSeq;
}

std::vector<LogRecord> LogBuffer::Unacked() const
{
	std::vector<LogRecord> cAll;
	int64 nAfter = m_nAcked;
	bool bMore = true;
	while( bMore )
	{
		std::vector<LogRecord> cPart = After( nAfter, 1 << 30, &bMore );
		if( cPart.empty() )
			break;
		cAll.insert( cAll.end(), cPart.begin(), cPart.end() );
		nAfter = cPart.back().m_nSeq;
	}
	return cAll;
}
