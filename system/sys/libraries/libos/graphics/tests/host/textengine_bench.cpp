/*  graphics::TextEngine benchmarks on the host: load, scroll, type, hit test.
 *  Prints one line per case: wall time and the cache counters.
 *
 *    TextEngineBench [paragraphs]     (default 100000)
 */

#include <graphics/textengine.h>
#include <pango/pangocairo.h>

#include <stdio.h>
#include <stdlib.h>
#include <string>
#include <sys/time.h>

using namespace graphics;

static double now_ms()
{
	struct timeval t;
	gettimeofday( &t, NULL );
	return t.tv_sec * 1000.0 + t.tv_usec / 1000.0;
}

static void report( const char* pzName, double vMs, TextEngine& e )
{
	TextEngineStats s = e.GetStats();
	printf( "%-34s %9.2f ms  layouts %6llu hit / %6llu miss (%6.1f ms)  strips %6llu hit / %6llu miss (%6.1f ms)  cached %zu layouts, %zu strips, %.1f MB\n",
		pzName, vMs, ( unsigned long long )s.nLayoutHits, ( unsigned long long )s.nLayoutMisses, s.nLayoutMicros / 1000.0,
		( unsigned long long )s.nStripHits, ( unsigned long long )s.nStripMisses, s.nStripMicros / 1000.0,
		s.nLayoutsCached, s.nStripsCached, s.nStripBytes / 1048576.0 );
	e.ResetStats();
}

int main( int argc, char** argv )
{
	int nParas = argc > 1 ? atoi( argv[1] ) : 100000;
	const double W = 800, H = 600;

	std::string cText;
	for( int i = 0; i < nParas; ++i )
	{
		cText += "Paragraph " + std::to_string( i ) + ": the quick brown fox jumps over the lazy dog";
		if( i % 7 == 0 )
			cText += ", and this one runs on long enough that it has to wrap onto a second line at 800 pixels wide";
		cText += "\n";
	}

	TextEngine e;
	PangoFontDescription* psFont = pango_font_description_from_string( "DejaVu Sans 10" );
	e.SetFont( psFont );
	pango_font_description_free( psFont );
	e.SetWidth( W );

	cairo_surface_t* s = cairo_image_surface_create( CAIRO_FORMAT_ARGB32, W, H );
	cairo_t* cr = cairo_create( s );
	TextDrawStyle sStyle;

	double t = now_ms();
	e.SetText( cText );
	report( "SetText", now_ms() - t, e );

	t = now_ms();
	e.SetViewport( 0, H );
	e.Draw( cr, 0, 0, 0, H, sStyle );
	report( "First screen", now_ms() - t, e );

	t = now_ms();
	for( int i = 0; i < 100; ++i )
		e.Draw( cr, 0, 0, 0, H, sStyle );
	report( "Same screen x100 (caret blinks)", now_ms() - t, e );

	t = now_ms();
	int nFrames = 0;
	for( double y = 0; y < 200 * H; y += 40, ++nFrames )
	{
		e.SetViewport( y, H );
		e.Draw( cr, 0, -y, y, y + H, sStyle );
	}
	char zName[64];
	snprintf( zName, sizeof( zName ), "Scroll 40px x%d", nFrames );
	report( zName, now_ms() - t, e );

	t = now_ms();
	double vMid = e.GetParagraphY( nParas / 2 );
	e.SetViewport( vMid, H );
	e.Draw( cr, 0, -vMid, vMid, vMid + H, sStyle );
	report( "Jump to the middle", now_ms() - t, e );

	t = now_ms();
	e.SetCaret( TextPos( nParas / 2, 10 ) );
	for( int i = 0; i < 1000; ++i )
	{
		e.InsertText( i % 6 == 5 ? " " : "x" );
		e.Draw( cr, 0, -vMid, vMid, vMid + H, sStyle );
	}
	report( "Type 1000 chars + redraw each", now_ms() - t, e );

	t = now_ms();
	for( int i = 0; i < 1000; ++i )
		e.Insert( TextPos( nParas / 2, 0 ), "\n" );
	report( "1000 newlines mid-document", now_ms() - t, e );

	t = now_ms();
	for( int i = 0; i < 10000; ++i )
		e.HitTest( ( i * 37 ) % ( int )W, vMid + ( i * 13 ) % ( int )H );
	report( "HitTest x10000", now_ms() - t, e );

	t = now_ms();
	for( int i = 0; i < 10000; ++i )
		e.ParagraphAtY( ( double )i * 997.0 );
	report( "ParagraphAtY x10000", now_ms() - t, e );

	t = now_ms();
	int nUndo = 0;
	while( e.Undo() )
		nUndo++;
	snprintf( zName, sizeof( zName ), "Undo all (%d steps)", nUndo );
	report( zName, now_ms() - t, e );

	cairo_destroy( cr );
	cairo_surface_destroy( s );
	return 0;
}
