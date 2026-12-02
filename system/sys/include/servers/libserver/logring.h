/*
 *  libserver: os::LogRing, the queue between a server's dbprintf() calls and
 *  the thread that sends them to syslogserver (dbprintf.cpp).
 *
 *  Any number of threads put lines in, one thread takes them out, and
 *  nothing waits or allocates: Put() is a copy and two atomic operations, so
 *  it can be called from any thread, a signal handler, a crash path or a
 *  static constructor.  When the ring is full Put() says so and the caller
 *  sends the line elsewhere (the kernel log); nothing is overwritten.
 *
 *  A bounded queue with a sequence number per slot (D. Vyukov's): a slot
 *  is free for the writer of position P when its number is P, and holds
 *  P's line when its number is P + 1.  Lines come out in the order they
 *  claimed their slots.  A writer that stops between claiming a slot and
 *  filling it (its thread killed there) holds up the lines behind it:
 *  Get() takes nothing more until it's filled.  Header only, so init's
 *  unit tests build it on the host.
 *
 *  No constructor: all zeroes is an empty ring (a slot keeps its number
 *  less its index), so a static one works before static constructors
 *  run, for a dbprintf() from another file's constructor.
 */
#ifndef __F_SERVERS_LIBSERVER_LOGRING_H__
#define __F_SERVERS_LIBSERVER_LOGRING_H__

#include <string.h>

namespace os
{

class LogRing
{
public:
	enum
	{
		SLOTS = 64,				/* a power of two */
		TEXT_SIZE = 504			/* bytes of a line kept, with its '\0' */
	};

	/* Copies the line in (cut at TEXT_SIZE - 1 bytes).  False if the
	   ring is full: the line isn't kept. */
	bool Put( int nLevel, const char *pzText )
	{
		unsigned nPos = m_nHead;
		for( ;; )
		{
			unsigned nIndex = nPos & ( SLOTS - 1 );
			Slot *psSlot = &m_asSlots[nIndex];
			int nDiff = (int)( psSlot->m_nSeq + nIndex - nPos );
			if( nDiff == 0 )
			{
				if( __sync_bool_compare_and_swap( &m_nHead, nPos, nPos + 1 ) )
				{
					psSlot->m_nLevel = nLevel;
					strncpy( psSlot->m_zText, pzText, TEXT_SIZE - 1 );
					psSlot->m_zText[TEXT_SIZE - 1] = '\0';
					__sync_synchronize();
					psSlot->m_nSeq = nPos + 1 - nIndex;		/* filled */
					return true;
				}
				nPos = m_nHead;
			}
			else if( nDiff < 0 )
			{
				__sync_fetch_and_add( &m_nDropped, 1 );
				return false;		/* full: the slot still holds a line Get() hasn't taken */
			}
			else
				nPos = m_nHead;		/* another writer took it: try the next */
		}
	}

	/* The oldest line (one reader only).  False if there's none ready. */
	bool Get( int *pnLevel, char *pzText )
	{
		unsigned nIndex = m_nTail & ( SLOTS - 1 );
		Slot *psSlot = &m_asSlots[nIndex];
		if( (int)( psSlot->m_nSeq + nIndex - ( m_nTail + 1 ) ) != 0 )
			return false;
		__sync_synchronize();
		*pnLevel = psSlot->m_nLevel;
		memcpy( pzText, psSlot->m_zText, TEXT_SIZE );
		__sync_synchronize();
		psSlot->m_nSeq = m_nTail + SLOTS - nIndex;		/* free for the writer one round on */
		m_nTail++;
		return true;
	}

	/* Lines Put() turned away, since this ring was made or Reset() */
	unsigned GetDropped() const { return m_nDropped; }

	/* Empty again (a fork()'s child: the reader thread isn't there) */
	void Reset()
	{
		m_nHead = m_nTail = 0;
		m_nDropped = 0;
		for( unsigned i = 0; i < SLOTS; i++ )
			m_asSlots[i].m_nSeq = 0;
	}

private:
	struct Slot
	{
		volatile unsigned m_nSeq;		/* its number, less its index */
		int m_nLevel;
		char m_zText[TEXT_SIZE];
	};
	Slot m_asSlots[SLOTS];
	volatile unsigned m_nHead;
	unsigned m_nTail;
	volatile unsigned m_nDropped;
};

}

#endif /* __F_SERVERS_LIBSERVER_LOGRING_H__ */
