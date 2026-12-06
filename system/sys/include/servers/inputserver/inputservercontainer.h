/*
 *  The Syllable input server
 *	inputservercontainer.h - Copyright (C) 2008 Dee Sharpe
 *
 *  This program is free software; you can redistribute it and/or
 *  modify it under the terms of version 2 of the GNU Library
 *  General Public License as published by the Free Software
 *  Foundation.
 *
 *  This program is distributed in the hope that it will be useful,
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 *  GNU General Public License for more details.
 *
 *  You should have received a copy of the GNU General Public License
 *  along with this program; if not, write to the Free Software
 *  Foundation, Inc., 59 Temple Place, Suite 330, Boston, MA  02111-1307  USA
 */

#ifndef __INPUT_SERVER_CONTAINER_H__
#define __INPUT_SERVER_CONTAINER_H__

#include <set>
#include <vector>

#include <atheos/kdebug.h>
#include <atheos/types.h>

#include <util/locker.h>

#include <sys/types.h>

namespace os
{

template<class T> class	InputServerContainer
{
public:
	InputServerContainer();
	~InputServerContainer();
	
	status_t	Insert( T* pcObject );
	status_t	Remove( T* pcObject );
	
	int	GetTabCount( void )	const	{ 	return( m_nTabCount );	}
	int	GetMaxCount( void )	const	{ 	return( m_nMaxCount );	}
	int	GetAvgCount( void )	const	{ 	return( m_nAvgCount );	}
	
	bool HasObj( T* pcObject ) const;
	
	void MakeEmpty( void );
	bool IsEmpty( void ) const		{ 	return( m_tSet.empty() );}
	
	T*	GetFirstObj( void );
	T*	Begin( void );
	T*	GetLastObj( void );
	T*	End( void );
	T*	GetNextObj( T* pcObject );
	
	/* A copy of the objects, taken with the lock held: safe to walk while
	 * the set changes, and never dereferences end() as End() does */
	void GetObjects( std::vector<T*>& cObjects ) const;
	
private:
	void IncCount( void );
	void DecCount( void );
	
	std::set<T*>	m_tSet;
	Locker			*m_pcSetLock;
	
	int	m_nTabCount;
	int	m_nMaxCount;
	int	m_nAvgCount;
	
};

template<class T>
void InputServerContainer<T>::IncCount()
{
	
	
    m_nTabCount++;

    m_nAvgCount = (m_nAvgCount + m_nTabCount) / 2;

    if ( m_nTabCount > m_nMaxCount ) {
	m_nMaxCount = m_nTabCount;
    }
}

template<class T>
void InputServerContainer<T>::DecCount()
{
	
	
    m_nTabCount--;

    m_nAvgCount = (m_nAvgCount + m_nTabCount) / 2;
}


template<class T>
InputServerContainer<T>::InputServerContainer()
{
	
	
	m_pcSetLock = new Locker("input_server_container");
	
	MakeEmpty();
}

template<class T>
InputServerContainer<T>::~InputServerContainer()
{
	
	
	MakeEmpty();
	
	delete m_pcSetLock;
}

template<class T>
status_t InputServerContainer<T>::Insert( T* pcObject )
{
	
	
	AutoLocker _lock_(m_pcSetLock);

	if(!pcObject)
		return -EFAULT;
	else {
		if(m_tSet.find(pcObject) != m_tSet.end())
			return -EPERM;
		else {
			m_tSet.insert(pcObject);
			IncCount();
			return EOK;
		}
	}
}

template<class T>
status_t InputServerContainer<T>::Remove( T* pcObject )
{
	
	
	AutoLocker _lock_(m_pcSetLock);

	if(!pcObject)
		return -EFAULT;
	else {
		if(m_tSet.find(pcObject) == m_tSet.end())
			return -EPERM;
		else {
			m_tSet.erase(pcObject);
			DecCount();
			return EOK;
		}
	}
}

template<class T>
bool InputServerContainer<T>::HasObj( T* pcObject ) const
{
	
	
	AutoLocker _lock_(m_pcSetLock);

	if(m_tSet.find(pcObject) == m_tSet.end())
		return false;
	else
		return true;
}

template<class T>
void InputServerContainer<T>::MakeEmpty( void )
{
	
	
	AutoLocker _lock_(m_pcSetLock);

    m_nTabCount	=	0;
    m_nMaxCount	=	0;
    m_nAvgCount	=	0;
	
    m_tSet.clear();
}

template<class T>
T* InputServerContainer<T>::GetFirstObj( void )
{
	
	
	return Begin();
}

template<class T>
T* InputServerContainer<T>::Begin( void )
{
	
	
	AutoLocker _lock_(m_pcSetLock);
	
	typename std::set<T*>::iterator it;
	
	it = m_tSet.begin();
	
	return (*it);
}

template<class T>
T* InputServerContainer<T>::GetLastObj( void )
{
	
	
	AutoLocker _lock_(m_pcSetLock);

	typename std::set<T*>::iterator it;
	
	it = --m_tSet.end();
	
	return (*it);
}

template<class T>
T* InputServerContainer<T>::End( void )
{
	AutoLocker _lock_(m_pcSetLock);
	typename std::set<T*>::iterator it;
	it = m_tSet.end();
	return (*it);
}

template<class T>
void InputServerContainer<T>::GetObjects( std::vector<T*>& cObjects ) const
{
	AutoLocker _lock_(m_pcSetLock);
	cObjects.assign( m_tSet.begin(), m_tSet.end() );
}

template<class T>
T* InputServerContainer<T>::GetNextObj( T* pcObject )
{
	
	
	AutoLocker _lock_(m_pcSetLock);
	
	typename std::set<T*>::iterator it;
	
	if((it = m_tSet.find(pcObject)) == m_tSet.end())
		return NULL;
	
	it++;
	
	return (*it);
}

}
#endif /* __INPUT_SERVER_CONTAINER_H__ */




