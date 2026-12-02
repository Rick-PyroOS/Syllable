/*
 *  The input server
 *
 *  InputServerSettings: the keyboard and mouse settings the input server
 *  shares with the appserver. Header-only so both servers can include it.
 *
 *  Sent by the input server in a DR_SET_INPUTSERVER_SETTINGS message as
 *  an object named INPUTSERVER_SETTINGS_NAME. The appserver gets it back with
 *  Message::FindObject( INPUTSERVER_SETTINGS_NAME, cSettings ).
 *
 *  This program is free software; you can redistribute it and/or
 *  modify it under the terms of version 2 of the GNU Library
 *  General Public License as published by the Free Software
 *  Foundation.
 */

#ifndef __F_INPUTSERVER_INPUTSETTINGS_H__
#define __F_INPUTSERVER_INPUTSETTINGS_H__

#include <string.h>
#include <atheos/types.h>
#include <util/flattenable.h>
#include <util/typecodes.h>

namespace os
{
#if 0
}	// Fool Emacs auto-indent
#endif

/* Type code for InputServerSettings in an os::Message */
enum { T_INPUTSERVER_SETTINGS = T_USER + 0x1501 };

/* Name of the object in the message */
static const char* const INPUTSERVER_SETTINGS_NAME = "_inputserver_settings";

class InputServerSettings : public Flattenable
{
public:
	enum { VERSION = 1 };

	InputServerSettings()
		: m_nKeyDelay( 0 ), m_nKeyRepeat( 0 ), m_nDoubleClickDelay( 0 ),
		  m_nDoubleClickTime( 0 ), m_nMouseSpeed( 0.0f ),
		  m_nMouseAcceleration( 0.0f ), m_bMouseSwapButtons( false ) {}

	// Keyboard
	bigtime_t	GetKeyDelay() const					{ return m_nKeyDelay; }
	void		SetKeyDelay( bigtime_t nDelay )		{ m_nKeyDelay = nDelay; }
	bigtime_t	GetKeyRepeat() const				{ return m_nKeyRepeat; }
	void		SetKeyRepeat( bigtime_t nRepeat )	{ m_nKeyRepeat = nRepeat; }

	// Mouse
	bigtime_t	GetDoubleClickDelay() const					{ return m_nDoubleClickDelay; }
	void		SetDoubleClickDelay( bigtime_t nDelay )		{ m_nDoubleClickDelay = nDelay; }
	int32		GetDoubleClickTime() const					{ return m_nDoubleClickTime; }
	void		SetDoubleClickTime( int32 nTime )			{ m_nDoubleClickTime = nTime; }
	float		GetMouseSpeed() const						{ return m_nMouseSpeed; }
	void		SetMouseSpeed( float nSpeed )				{ m_nMouseSpeed = nSpeed; }
	float		GetMouseAcceleration() const				{ return m_nMouseAcceleration; }
	void		SetMouseAcceleration( float nAccel )		{ m_nMouseAcceleration = nAccel; }
	bool		GetMouseSwapButtons() const					{ return m_bMouseSwapButtons; }
	void		SetMouseSwapButtons( bool bSwap )			{ m_bMouseSwapButtons = bSwap; }

	// Flattenable
	virtual int		GetType( void ) const	{ return T_INPUTSERVER_SETTINGS; }

	virtual size_t	GetFlattenedSize( void ) const
	{
		return sizeof( Flat_s );
	}

	virtual status_t Flatten( uint8* pBuffer, size_t nSize ) const
	{
		if( pBuffer == NULL || nSize < sizeof( Flat_s ) )
			return -1;

		Flat_s sFlat;
		memset( &sFlat, 0, sizeof( sFlat ) );
		sFlat.nVersion				= VERSION;
		sFlat.nKeyDelay				= m_nKeyDelay;
		sFlat.nKeyRepeat			= m_nKeyRepeat;
		sFlat.nDoubleClickDelay		= m_nDoubleClickDelay;
		sFlat.nDoubleClickTime		= m_nDoubleClickTime;
		sFlat.nMouseSpeed			= m_nMouseSpeed;
		sFlat.nMouseAcceleration	= m_nMouseAcceleration;
		sFlat.nMouseSwapButtons		= m_bMouseSwapButtons ? 1 : 0;
		memcpy( pBuffer, &sFlat, sizeof( sFlat ) );
		return 0;
	}

	virtual status_t Unflatten( const uint8* pBuffer )
	{
		if( pBuffer == NULL )
			return -1;

		Flat_s sFlat;
		memcpy( &sFlat, pBuffer, sizeof( sFlat ) );
		if( sFlat.nVersion != VERSION )
			return -1;

		m_nKeyDelay				= sFlat.nKeyDelay;
		m_nKeyRepeat			= sFlat.nKeyRepeat;
		m_nDoubleClickDelay		= sFlat.nDoubleClickDelay;
		m_nDoubleClickTime		= sFlat.nDoubleClickTime;
		m_nMouseSpeed			= sFlat.nMouseSpeed;
		m_nMouseAcceleration	= sFlat.nMouseAcceleration;
		m_bMouseSwapButtons		= sFlat.nMouseSwapButtons != 0;
		return 0;
	}

private:
	/* On-the-wire layout. Both servers are built from this header, so a
	 * plain struct is enough; bump VERSION if it changes. */
	struct Flat_s
	{
		uint32		nVersion;
		int32		nDoubleClickTime;
		bigtime_t	nKeyDelay;
		bigtime_t	nKeyRepeat;
		bigtime_t	nDoubleClickDelay;
		float		nMouseSpeed;
		float		nMouseAcceleration;
		uint32		nMouseSwapButtons;
		uint32		nReserved;
	};

	bigtime_t	m_nKeyDelay;
	bigtime_t	m_nKeyRepeat;
	bigtime_t	m_nDoubleClickDelay;
	int32		m_nDoubleClickTime;
	float		m_nMouseSpeed;
	float		m_nMouseAcceleration;
	bool		m_bMouseSwapButtons;
};

}

#endif /* __F_INPUTSERVER_INPUTSETTINGS_H__ */
