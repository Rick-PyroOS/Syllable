/*  CallbackList - os::CallbackList, the lambda handlers behind a widget's on_*() events.
 *
 *  This library is free software; you can redistribute it and/or
 *  modify it under the terms of version 2 of the GNU Library
 *  General Public License as published by the Free Software
 *  Foundation.
 *
 *  This library is distributed in the hope that it will be useful,
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 *  Library General Public License for more details.
 */

#ifndef	__F_UTIL_CALLBACKLIST_H__
#define	__F_UTIL_CALLBACKLIST_H__

#include <functional>
#include <memory>
#include <vector>
#include <utility>

namespace os
{

/** Identifies one handler in a CallbackList; 0 or less means none */
typedef int HandlerId;

/** The handlers registered for one event.
 * \par Description:
 *	A widget keeps one CallbackList per event and exposes it as on_*():
 * \code
 *	class TextField : public Control
 *	{
 *	public:
 *		HandlerId on_changed( std::function<void( const String& )> fn ) { return m_cChanged.Add( std::move( fn ) ); }
 *		bool remove_handler( HandlerId nId ) { return m_cChanged.Remove( nId ); }
 *	private:
 *		void _TextEdited() { m_cChanged( GetText() ); }
 *		CallbackList<const String&> m_cChanged;
 *	};
 * \endcode
 *	Handlers run in the order they were added.
 * \par
 *	A handler may, while it runs:
 *	- remove itself or any other handler (a removed handler that hasn't
 *	  run yet in this call doesn't run);
 *	- add handlers (they run from the next call on);
 *	- delete the object that owns the list (the call stops after that
 *	  handler, and touches nothing of the list).
 * \par
 *	Not thread-safe: like the rest of a widget, use it with its window
 *	locked.  It is header-only, so it adds nothing to libos's ABI.
 *****************************************************************************/

template<typename... Args>
class CallbackList
{
public:
	typedef std::function<void( Args... )> Function;

	CallbackList() : m_nNextId( 1 ), m_nDepth( 0 ), m_bDirty( false ), m_pbAlive( std::make_shared<bool>( true ) ) {}
	~CallbackList() { *m_pbAlive = false; }

	/** Add a handler.  \return Its id, for Remove(); 0 if fn is empty */
	HandlerId Add( Function fn )
	{
		if( !fn )
			return 0;
		HandlerId nId = m_nNextId++;
		if( m_nNextId <= 0 )
			m_nNextId = 1;
		if( m_nDepth > 0 )
			m_cAdded.push_back( Entry( nId, std::move( fn ) ) );	// m_cEntries mustn't move while a handler in it runs
		else
			m_cEntries.push_back( Entry( nId, std::move( fn ) ) );
		return nId;
	}

	/** Add a handler under an id the caller chose (> 0), so one object can
	 *  keep ids unique across several lists and remove by id alone.
	 *  \return nId, or 0 if fn is empty or nId isn't positive */
	HandlerId Add( Function fn, HandlerId nId )
	{
		if( !fn || nId <= 0 )
			return 0;
		if( m_nDepth > 0 )
			m_cAdded.push_back( Entry( nId, std::move( fn ) ) );
		else
			m_cEntries.push_back( Entry( nId, std::move( fn ) ) );
		return nId;
	}

	/** Remove a handler.  \return True if it was there */
	bool Remove( HandlerId nId )
	{
		if( nId <= 0 )
			return false;
		for( size_t i = 0; i < m_cEntries.size(); ++i )
		{
			if( m_cEntries[i].nId == nId )
			{
				if( m_nDepth > 0 )
				{
					// It may be the one running: mark it, erase it when the call ends
					m_cEntries[i].nId = 0;
					m_bDirty = true;
				}
				else
					m_cEntries.erase( m_cEntries.begin() + i );
				return true;
			}
		}
		for( size_t i = 0; i < m_cAdded.size(); ++i )
		{
			if( m_cAdded[i].nId == nId )
			{
				m_cAdded.erase( m_cAdded.begin() + i );
				return true;
			}
		}
		return false;
	}

	/** Remove every handler */
	void Clear()
	{
		m_cAdded.clear();
		if( m_nDepth > 0 )
		{
			for( size_t i = 0; i < m_cEntries.size(); ++i )
				m_cEntries[i].nId = 0;
			m_bDirty = true;
		}
		else
			m_cEntries.clear();
	}

	/** True if no handler is registered */
	bool IsEmpty() const
	{
		if( !m_cAdded.empty() )
			return false;
		for( size_t i = 0; i < m_cEntries.size(); ++i )
			if( m_cEntries[i].nId > 0 )
				return false;
		return true;
	}

	/** Run every handler with these arguments */
	void operator()( Args... args )
	{
		CallGuard cGuard( this );	// ends the call even if a handler throws
		size_t nCount = m_cEntries.size();

		for( size_t i = 0; i < nCount; ++i )
		{
			if( m_cEntries[i].nId <= 0 )
				continue;
			m_cEntries[i].fn( args... );
			if( !*cGuard.pbAlive )
				return;	// the list was deleted by the handler: touch nothing
		}
	}

private:
	struct CallGuard
	{
		CallGuard( CallbackList* pcList_ ) : pcList( pcList_ ), pbAlive( pcList_->m_pbAlive ) { pcList->m_nDepth++; }
		~CallGuard()
		{
			if( *pbAlive && --pcList->m_nDepth == 0 )
				pcList->_Compact();
		}
		CallbackList* pcList;
		std::shared_ptr<bool> pbAlive;
	};
	struct Entry
	{
		Entry( HandlerId nId_, Function fn_ ) : nId( nId_ ), fn( std::move( fn_ ) ) {}
		HandlerId nId;
		Function fn;
	};

	void _Compact()
	{
		if( m_bDirty )
		{
			std::vector<Entry> cKeep;
			for( size_t i = 0; i < m_cEntries.size(); ++i )
				if( m_cEntries[i].nId > 0 )
					cKeep.push_back( std::move( m_cEntries[i] ) );
			m_cEntries.swap( cKeep );
			m_bDirty = false;
		}
		for( size_t i = 0; i < m_cAdded.size(); ++i )
			m_cEntries.push_back( std::move( m_cAdded[i] ) );
		m_cAdded.clear();
	}

	CallbackList( const CallbackList& );		// not copyable: handlers capture their owner
	CallbackList& operator=( const CallbackList& );

	std::vector<Entry> m_cEntries;
	std::vector<Entry> m_cAdded;	// added while a call runs
	HandlerId m_nNextId;
	int m_nDepth;
	bool m_bDirty;
	std::shared_ptr<bool> m_pbAlive;
};

}

#endif	// __F_UTIL_CALLBACKLIST_H__
