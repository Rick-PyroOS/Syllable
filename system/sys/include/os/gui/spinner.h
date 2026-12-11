/*  libsyllable.so - the highlevel API library for Syllable
 *  Copyright (C) 1999 - 2001 Kurt Skauen
 *  Copyright (C) 2003 - 2005 Syllable Team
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

#ifndef __F_SPINNER_H__
#define __F_SPINNER_H__

#include <gui/textfield.h>

namespace os
{
#if 0	// Fool Emacs auto-indent
}
#endif

/** A number field with up and down arrows: kept for the code that uses it.
 * \ingroup gui
 * \par Description:
 *	Spinner is a NumberField now (the field, its arrows, the keys and the
 *	wheel are NumberField's), with Spinner's old names on top: a printf
 *	format whose precision sets the decimals ("%.2f" shows two), a
 *	minimum, a maximum and a step.  Its value is a double (GetValue(),
 *	the message's "value"), and the message is sent each time the value
 *	changes.  New code should use NumberField.
 *****************************************************************************/
class Spinner : public NumberField
{
public:
    Spinner( Rect cFrame, const String& cName, double vValue, Message* pcMessage,
	     uint32 nResizeMask = CF_FOLLOW_LEFT | CF_FOLLOW_TOP, uint32 nFlags  = WID_WILL_DRAW | WID_CLEAR_BACKGROUND );
	virtual ~Spinner();

    void	SetFormat( const char* pzStr );
    const String& GetFormat() const;
    void	SetMinValue( double vValue );
    void	SetMaxValue( double vValue );
    void	SetMinMax( double vMin, double vMax ) { SetRange( vMin, vMax ); }
    void	SetScale( double vScale );
    void	Increment();
    void	Decrement();
    void	SetMinPreferredSize( int nWidthChars );
    void	SetMaxPreferredSize( int nWidthChars );
    double	GetMinValue() const;
    double	GetMaxValue() const;
    double	GetStep() const;
    double	GetScale() const;

    virtual void    SetValue( Variant cValue, bool bInvoke = true );
    virtual Variant GetValue() const;
    virtual bool Invoked( Message* pcMessage );

private:
    Spinner& operator=( const Spinner& );
    Spinner( const Spinner& );

    String m_cFormat;
    double m_vScale;
};

} // end of namespace os

#endif // __F_SPINNER_H__
