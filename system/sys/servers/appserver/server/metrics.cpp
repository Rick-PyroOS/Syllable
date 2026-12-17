/*
 *  The Syllable application server
 *  Compositor metrics and the compositor's periodic tick
 *
 *  This program is free software; you can redistribute it and/or
 *  modify it under the terms of version 2 of the GNU Library
 *  General Public License as published by the Free Software
 *  Foundation.
 */

#include <string.h>
#include <stdio.h>
#include <atheos/kdebug.h>
#include <atheos/threads.h>
#include <atheos/semaphore.h>
#include <util/locker.h>

#include "metrics.h"
#include "server.h"
#include "layer.h"
#include "toplayer.h"

using namespace os;

bool g_bCompositorMetrics = false;
bool g_bShowRepaints = false;

extern TopLayer* g_pcTopView;

static Locker s_cMetricsLock( "compositor_metrics" );
static CompositorMetrics_s s_sMetrics;
static bigtime_t s_nGateClosedAt = 0;	// written only by the thread holding the gate closed
static const bigtime_t METRICS_PERIOD = 5000000LL;
static const bigtime_t TICK_PERIOD = 50000LL;

namespace compositor
{

CompositorMetrics_s* Lock()
{
	s_cMetricsLock.Lock();
	return ( &s_sMetrics );
}

void Unlock()
{
	s_cMetricsLock.Unlock();
}

void AddUpdate( bigtime_t nTime )
{
	if( !g_bCompositorMetrics )
		return;
	CompositorMetrics_s* psM = Lock();
	psM->nUpdates++;
	psM->nUpdateTime += nTime;
	Unlock();
}

void AddBlit( int nRects, int64 nPixels, bigtime_t nTime )
{
	if( !g_bCompositorMetrics || nRects == 0 )
		return;
	CompositorMetrics_s* psM = Lock();
	psM->nBlitRects += nRects;
	psM->nBlitPixels += nPixels;
	psM->nBlitTime += nTime;
	Unlock();
}

void AddCompose( int nRects, int64 nPixels, bigtime_t nTime )
{
	if( !g_bCompositorMetrics )
		return;
	CompositorMetrics_s* psM = Lock();
	psM->nComposeCalls++;
	psM->nBlendRects += nRects;
	psM->nBlendPixels += nPixels;
	psM->nComposeTime += nTime;
	Unlock();
}

void AddPresent( int nRects, int64 nPixels, bigtime_t nTime, bool bLate )
{
	if( !g_bCompositorMetrics )
		return;
	CompositorMetrics_s* psM = Lock();
	psM->nPresents++;
	psM->nPresentRects += nRects;
	psM->nPresentPixels += nPixels;
	psM->nPresentTime += nTime;
	if( bLate )
		psM->nLatePresents++;
	Unlock();
}

void AddCursorMove( bigtime_t nTime )
{
	if( !g_bCompositorMetrics )
		return;
	CompositorMetrics_s* psM = Lock();
	psM->nCursorMoves++;
	psM->nCursorTime += nTime;
	Unlock();
}

void AddCursorHide()
{
	if( !g_bCompositorMetrics )
		return;
	CompositorMetrics_s* psM = Lock();
	psM->nCursorHides++;
	Unlock();
}

void GateClosed()
{
	s_nGateClosedAt = g_bCompositorMetrics ? get_system_time() : 0;
}

void GateOpened()
{
	if( s_nGateClosedAt == 0 )
		return;
	bigtime_t nHeld = get_system_time() - s_nGateClosedAt;
	s_nGateClosedAt = 0;
	if( !g_bCompositorMetrics )
		return;
	CompositorMetrics_s* psM = Lock();
	psM->nGateClosedTime += nHeld;
	Unlock();
}

/* "1.9Mpx", "40kpx", "312px" */
static void format_pixels( char* pzBuf, size_t nSize, int64 nPixels )
{
	if( nPixels >= 1000000 )
		snprintf( pzBuf, nSize, "%.1fMpx", double( nPixels ) / 1000000.0 );
	else if( nPixels >= 1000 )
		snprintf( pzBuf, nSize, "%.0fkpx", double( nPixels ) / 1000.0 );
	else
		snprintf( pzBuf, nSize, "%dpx", int( nPixels ) );
}

static void print_metrics( bigtime_t nPeriod )
{
	CompositorMetrics_s sM;
	CompositorMetrics_s* psM = Lock();
	sM = *psM;
	memset( psM, 0, sizeof( *psM ) );
	Unlock();

	char zBlit[32], zBlend[32], zPresent[32];
	format_pixels( zBlit, sizeof( zBlit ), sM.nBlitPixels );
	format_pixels( zBlend, sizeof( zBlend ), sM.nBlendPixels );
	format_pixels( zPresent, sizeof( zPresent ), sM.nPresentPixels );

	const char* pzMode = "direct";
	const char* pzCursor = "sprite";
	if( g_pcTopView != NULL )
	{
		if( g_pcTopView->HasShadowScreen() )
			pzMode = "shadow";
		if( g_pcTopView->HasCursorOverlay() )
			pzCursor = "overlay";
	}

	dbprintf( "compositor: %.1fs upd=%d (%.1fms) blit=%s/%d (%.1fms) blend=%s/%d (%.1fms) "
		"present=%d %s/%d (%.1fms) late=%d cursor=%d (%.1fms) cursorhide=%d gate=%.1fms mode=%s cursor=%s\n",
		double( nPeriod ) / 1000000.0,
		sM.nUpdates, double( sM.nUpdateTime ) / 1000.0,
		zBlit, sM.nBlitRects, double( sM.nBlitTime ) / 1000.0,
		zBlend, sM.nBlendRects, double( sM.nComposeTime ) / 1000.0,
		sM.nPresents, zPresent, sM.nPresentRects, double( sM.nPresentTime ) / 1000.0,
		sM.nLatePresents,
		sM.nCursorMoves, double( sM.nCursorTime ) / 1000.0,
		sM.nCursorHides, double( sM.nGateClosedTime ) / 1000.0,
		pzMode, pzCursor );
}

static int32 tick_thread( void* )
{
	bigtime_t nLastPrint = get_system_time();
	bool bWasOn = false;

	for( ;; )
	{
		snooze( TICK_PERIOD );
		bigtime_t nNow = get_system_time();

		if( g_pcTopView != NULL && g_pcTopView->NeedsTick( nNow ) )
		{
			g_cLayerGate.Close();
			g_pcTopView->Tick( nNow );
			g_cLayerGate.Open();
		}

		if( !g_bCompositorMetrics )
		{
			bWasOn = false;
			continue;
		}
		if( !bWasOn )
		{
			/* Just switched on: start a fresh period */
			Lock();
			memset( &s_sMetrics, 0, sizeof( s_sMetrics ) );
			Unlock();
			nLastPrint = nNow;
			bWasOn = true;
			continue;
		}
		if( nNow - nLastPrint >= METRICS_PERIOD )
		{
			print_metrics( nNow - nLastPrint );
			nLastPrint = nNow;
		}
	}
	return ( 0 );
}

void StartTick()
{
	static bool bStarted = false;
	if( bStarted )
		return;
	bStarted = true;
	thread_id hThread = spawn_thread( "compositor_tick", (void*)tick_thread, DISPLAY_PRIORITY, 0, NULL );
	if( hThread >= 0 )
		resume_thread( hThread );
}

}	// namespace compositor

void compositor_gate_closed()
{
	compositor::GateClosed();
}

void compositor_gate_opened()
{
	compositor::GateOpened();
}
