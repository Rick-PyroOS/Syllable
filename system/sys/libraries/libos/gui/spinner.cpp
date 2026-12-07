/*  libsyllable.so - the highlevel API library for Syllable
 *  Copyright (C) 1999 - 2001 Kurt Skauen
 *  Copyright (C) 2003 - 2004 The Syllable Team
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
 *
 *  You should have received a copy of the GNU Library General Public
 *  License along with this library; if not, write to the Free
 *  Software Foundation, Inc., 59 Temple Place - Suite 330, Boston,
 *  MA 02111-1307, USA
 */

#include <gui/spinner.h>
#include <util/message.h>

#include <stdlib.h>
#include <string.h>

using namespace os;

// The decimals a printf format asks for: "%.2f" is 2, "%f" is 6, "%g" or
// "%d" is 0
static int format_decimals( const char* pzFormat )
{
	const char* p = strchr( pzFormat, '%' );
	if( p == NULL )
		return 2;
	const char* pzDot = strchr( p, '.' );
	if( pzDot != NULL )
		return atoi( pzDot + 1 );
	const char* pzConv = p + 1 + strspn( p + 1, "-+ #0123456789l" );
	return ( *pzConv == 'f' || *pzConv == 'e' ) ? 6 : 0;
}

Spinner::Spinner( Rect cFrame, const String& cName, double vValue, Message * pcMessage, uint32 nResizeMask, uint32 nFlags )
	: NumberField( cFrame, cName, vValue, pcMessage, nResizeMask, nFlags | WID_FULL_UPDATE_ON_RESIZE )
{
	m_vScale = 1.0;
	// The old defaults: -100 to 100 in steps of 0.1, two decimals
	SetRange( -100.0, 100.0 );
	SetStep( 0.1 );
	SetFormat( "%.2f" );
	SetNumber( vValue, false );
	// The message goes each time the value changes, as it always did
	on_value_changed( [this]( double ) { Invoke(); } );
}

Spinner::~Spinner()
{
}

void Spinner::SetFormat( const char *pzStr )
{
	m_cFormat = pzStr != NULL ? pzStr : "%.2f";
	SetDecimals( format_decimals( m_cFormat.c_str() ) );
}

const String & Spinner::GetFormat() const
{
	return m_cFormat;
}

void Spinner::SetMinValue( double vValue )
{
	SetRange( vValue, GetMaximum() );
}

void Spinner::SetMaxValue( double vValue )
{
	SetRange( GetMinimum(), vValue );
}

void Spinner::SetScale( double vScale )
{
	m_vScale = vScale;
}

void Spinner::Increment()
{
	Step( 1 );
}

void Spinner::Decrement()
{
	Step( -1 );
}

void Spinner::SetMinPreferredSize( int nWidthChars )
{
	SetPreferredWidthInChars( nWidthChars );
}

void Spinner::SetMaxPreferredSize( int nWidthChars )
{
}

double Spinner::GetMinValue() const
{
	return GetMinimum();
}

double Spinner::GetMaxValue() const
{
	return GetMaximum();
}

double Spinner::GetStep() const
{
	return GetStepSize();
}

double Spinner::GetScale() const
{
	return m_vScale;
}

void Spinner::SetValue( Variant cValue, bool bInvoke )
{
	SetNumber( cValue.AsDouble(), bInvoke );
}

Variant Spinner::GetValue() const
{
	return Variant( GetNumber() );
}

bool Spinner::Invoked( Message * pcMessage )
{
	pcMessage->AddVariant( "value", Variant( GetNumber() ) );
	return true;
}
