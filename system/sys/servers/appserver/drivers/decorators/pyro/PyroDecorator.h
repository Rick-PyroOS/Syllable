/*
 *  "Pyro" Window-Decorator
 *  Copyright (C) 2026 The Pyro developers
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
 */

#ifndef __F_PYRODECORATOR_H__
#define __F_PYRODECORATOR_H__

#include <windowdecorator.h>

#include <string>
#include <vector>

#include <cairo/cairo.h>

using namespace os;

/* Pyro's window border, drawn with cairo: rounded corners (the border layer's
   shape region), a gradient title bar with the theme's flame accent on the
   active window, and flat buttons that light up under the mouse, their
   glyphs one-colour SVGs from the theme (config/themes/<theme>/buttons). */
class PyroDecorator : public os::WindowDecorator
{
public:
	PyroDecorator( Layer* pcLayer, uint32 nWndFlags );
	virtual ~PyroDecorator();

	virtual hit_item HitTest( const Point& cPosition );
	virtual void FrameSized( const Rect& cNewFrame );
	virtual Rect GetBorderSize();
	virtual Point GetMinimumSize();
	virtual void SetFlags( uint32 nFlags );
	virtual void FontChanged();
	virtual void SetTitle( const char* pzTitle );
	virtual void SetWindowFlags( uint32 nFlags );
	virtual void SetFocusState( bool bHasFocus );
	virtual void SetButtonState( uint32 nButton, bool bPushed );
	virtual void SetHoverItem( hit_item eItem );
	virtual void Render( const Rect& cUpdateRect );

private:
	void _CalculateBorderSizes();
	void _Layout();
	void _UpdateShape();
	int _TopRadius() const;
	int _Coverage( int x, int y, int nWidth, int nHeight ) const;
	int _Inset( int y, int nWidth, int nHeight, int nMinCoverage ) const;
	int _OutlineCoverage() const { return ( m_bSmooth ? FULL_COVERAGE : HALF_COVERAGE ); }
	void _DrawSmoothEdge( int nWidth, int nHeight );

	cairo_t* _BeginCairo( cairo_surface_t** ppsSurface );
	void _EndCairo( cairo_t* psCairo, cairo_surface_t* psSurface );

	void _DrawOutline( cairo_t* psCairo, int nWidth, int nHeight );

	enum { FULL_COVERAGE = 16, HALF_COVERAGE = 8 };	// of 4 x 4 samples a pixel
	void _DrawTitle( cairo_t* psCairo, int nWidth );
	void _DrawButton( cairo_t* psCairo, hit_item eItem, const Rect& cRect, const char* pzGlyph );

	std::string	m_cTitle;
	uint32		m_nFlags;
	Rect		m_cBounds;

	Rect		m_cCloseRect;
	Rect		m_cZoomRect;
	Rect		m_cMinimizeRect;
	Rect		m_cDragRect;

	float		m_vLeftBorder;
	float		m_vTopBorder;
	float		m_vRightBorder;
	float		m_vBottomBorder;

	bool		m_bHasFocus;
	bool		m_bCloseState;
	bool		m_bZoomState;
	bool		m_bMinimizeState;
	hit_item	m_eHoverItem;
	bool		m_bSmooth;	// antialiased corners: the layer has a backbuffer, so the server composes them
	bool		m_bOwnsShape;	// the layer's shape is ours (not the window's own)
};

#endif // __F_PYRODECORATOR_H__
