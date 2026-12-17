/*
 *  The Syllable application server
 *  Compositor metrics and the compositor's periodic tick
 *
 *  This program is free software; you can redistribute it and/or
 *  modify it under the terms of version 2 of the GNU Library
 *  General Public License as published by the Free Software
 *  Foundation.
 */

#ifndef __F_METRICS_H__
#define __F_METRICS_H__

#include <atheos/types.h>
#include <atheos/time.h>
#include <gui/rect.h>

/* Counters for what the compositor does, so the shadow screen can be
   compared with drawing straight to the framebuffer.  Collected only while
   AppserverConfig "compositor_metrics" is on; every 5 seconds the tick
   thread prints one line with dbprintf() and starts again:

     compositor: 5.0s upd=312 (41.2ms) blit=1.9Mpx/530 (12.0ms)
       blend=40kpx/96 (3.1ms) present=280 2.1Mpx/610 (9.8ms) late=2
       cursor=0 (0.0ms) cursorhide=280 gate=120.3ms mode=shadow

   Times are microseconds of get_system_time() summed over the period. */
struct CompositorMetrics_s
{
	int		nUpdates;		// TopLayer::UpdateRegions() calls
	bigtime_t	nUpdateTime;
	int		nBlitRects;		// _BlitToScreen(): rects copied from backbuffers
	int64		nBlitPixels;
	bigtime_t	nBlitTime;
	int		nComposeCalls;		// ComposeRegion() calls that had work
	int		nBlendRects;
	int64		nBlendPixels;		// pixels blended (DM_BLEND)
	bigtime_t	nComposeTime;
	int		nPresents;		// TopLayer::Present() calls that copied something
	int		nPresentRects;
	int64		nPresentPixels;
	bigtime_t	nPresentTime;
	int		nLatePresents;		// presents done by the tick (damage nobody presented)
	int		nCursorMoves;		// cursor overlay moves
	bigtime_t	nCursorTime;
	int		nCursorHides;		// SrvSprite hides that erased a sprite
	bigtime_t	nGateClosedTime;	// g_cLayerGate held closed (exclusive)
};

/* Cached settings, written by AppserverConfig, read on the hot paths */
extern bool g_bCompositorMetrics;	// "compositor_metrics"
extern bool g_bShowRepaints;		// "show_repaints"

namespace compositor
{
	/* The counters, to update with the metrics lock held (Lock()/Unlock()),
	   only when g_bCompositorMetrics is set */
	CompositorMetrics_s* Lock();
	void	Unlock();

	inline bigtime_t Now() { return ( g_bCompositorMetrics ? get_system_time() : 0 ); }

	void	AddUpdate( bigtime_t nTime );
	void	AddBlit( int nRects, int64 nPixels, bigtime_t nTime );
	void	AddCompose( int nRects, int64 nPixels, bigtime_t nTime );
	void	AddPresent( int nRects, int64 nPixels, bigtime_t nTime, bool bLate );
	void	AddCursorMove( bigtime_t nTime );
	void	AddCursorHide();

	/* g_cLayerGate Close() and Open() (layer.h) */
	void	GateClosed();
	void	GateOpened();

	inline int64 Area( const os::IRect& cRect ) { return ( int64( cRect.Width() + 1 ) * int64( cRect.Height() + 1 ) ); }

	/* Starts the compositor tick: the metrics line every 5 s, the repaint
	   highlights taken away after 250 ms, and damage in the shadow screen
	   nobody presented copied to the screen.  Once, after the TopLayer exists. */
	void	StartTick();
}

#endif // __F_METRICS_H__
