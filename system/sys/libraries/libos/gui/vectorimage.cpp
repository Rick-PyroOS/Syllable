/*  libos - the highlevel API library for Pyro
 *  Copyright (C) 2026 The Pyro developers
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

#include <gui/vectorimage.h>
#include <graphics/svgimage.h>
#include <graphics/colour.h>
#include <graphics/controllook.h>
#include <graphics/defaultcontrollook.h>
#include <sys/stat.h>
#include <util/resources.h>
#include <storage/file.h>
#include <atheos/image.h>

#include <vector>
#include <string.h>

using namespace os;

class VectorImage::Private
{
public:
	Private() : m_pcSVG( NULL ), m_bTint( false ), m_nMonochrome( -1 ), m_bSize( false ), m_bGray( false ) {}
	~Private()
	{
		if( m_pcSVG != NULL )
			m_pcSVG->Release();
	}
	void Set( graphics::SVGImage* pcSVG )
	{
		if( pcSVG != NULL )
			pcSVG->AddRef();
		if( m_pcSVG != NULL )
			m_pcSVG->Release();
		m_pcSVG = pcSVG;
	}
	void CopyFrom( const Private& c )
	{
		Set( c.m_pcSVG );
		m_cThemeName = c.m_cThemeName;
		m_bTint = c.m_bTint;
		m_sTint = c.m_sTint;
		m_nMonochrome = c.m_nMonochrome;
		m_bSize = c.m_bSize;
		m_cSize = c.m_cSize;
		m_bGray = c.m_bGray;
	}

	// The SVG to draw now, a new reference (NULL if none): a theme icon is
	// looked up again each time (the SVG cache makes that a map lookup),
	// so it follows the theme
	graphics::SVGImage* Get() const
	{
		if( !m_cThemeName.empty() )
		{
			graphics::SVGImage* pcSVG = graphics::ControlLook::Get()->FindIcon( m_cThemeName );
			if( pcSVG != NULL )
				return( pcSVG );
		}
		if( m_pcSVG != NULL )
			m_pcSVG->AddRef();
		return( m_pcSVG );
	}

	graphics::SVGImage* m_pcSVG;	// the SVG, or a theme icon's resource fallback
	String m_cThemeName;
	bool m_bTint;
	Color32_s m_sTint;
	int m_nMonochrome;		// -1: the SVG's IsMonochrome()
	bool m_bSize;
	Point m_cSize;
	bool m_bGray;			// ApplyFilter( F_GRAY )
};

static graphics::SVGImage* svg_from_resource( const String& cName )
{
	// The stream reads through the file and the resources: all three live
	// until it has been read
	std::vector<char> cData;
	try
	{
		File cSelf( open_image_file( get_image_id() ) );
		Resources cResources( &cSelf );
		ResStream* pcStream = cResources.GetResourceStream( cName );
		if( pcStream == NULL )
			return( NULL );
		char zBuffer[4096];
		ssize_t nRead;
		while( ( nRead = pcStream->Read( zBuffer, sizeof( zBuffer ) ) ) > 0 )
			cData.insert( cData.end(), zBuffer, zBuffer + nRead );
		delete pcStream;
	}
	catch( ... )
	{
		return( NULL );		// no image file, or no resources in it
	}
	if( cData.empty() )
		return( NULL );
	return( graphics::SVGImage::FromData( &cData[0], cData.size() ) );
}

VectorImage* VectorImage::ForApplication( const String& cName )
{
	if( cName.empty() || strchr( cName.c_str(), '/' ) != NULL )
		return( NULL );
	String cTheme;
	graphics::DefaultControlLook* pcLook = dynamic_cast<graphics::DefaultControlLook*>( graphics::ControlLook::Get() );
	if( pcLook != NULL )
		cTheme = pcLook->GetThemeName();
	const char* const apzThemes[] = { cTheme.c_str(), "Pyro" };
	for( int i = 0; i < 2; i++ )
	{
		if( apzThemes[i][0] == '\0' || strchr( apzThemes[i], '/' ) != NULL || ( i == 1 && cTheme == "Pyro" ) )
			continue;
		const String cPath = String( "/system/config/themes/" ) + apzThemes[i] + "/apps/" + cName + ".svg";
		struct stat sStat;
		if( stat( cPath.c_str(), &sStat ) < 0 )
			continue;
		VectorImage* pcIcon = Load( cPath );
		if( pcIcon != NULL )
			return( pcIcon );
	}
	return( NULL );
}

VectorImage::VectorImage()
{
	m = new Private;
}

VectorImage::VectorImage( graphics::SVGImage* pcImage )
{
	m = new Private;
	m->Set( pcImage );
}

VectorImage::VectorImage( const VectorImage& cOther ) : Image()
{
	m = new Private;
	m->CopyFrom( *cOther.m );
}

VectorImage::~VectorImage()
{
	delete m;
}

VectorImage& VectorImage::operator=( const VectorImage& cOther )
{
	if( &cOther != this )
		m->CopyFrom( *cOther.m );
	return( *this );
}

VectorImage* VectorImage::Load( const String& cPath )
{
	graphics::SVGImage* pcSVG = graphics::SVGImage::Load( cPath );
	if( pcSVG == NULL )
		return( NULL );
	VectorImage* pcImage = new VectorImage( pcSVG );
	pcSVG->Release();
	return( pcImage );
}

VectorImage* VectorImage::FromData( const char* pzData, size_t nLen )
{
	graphics::SVGImage* pcSVG = graphics::SVGImage::FromData( pzData, nLen );
	if( pcSVG == NULL )
		return( NULL );
	VectorImage* pcImage = new VectorImage( pcSVG );
	pcSVG->Release();
	return( pcImage );
}

VectorImage* VectorImage::FromTheme( const String& cName )
{
	VectorImage* pcImage = new VectorImage;
	// A name, never a path
	if( cName.empty() || strchr( cName.c_str(), '/' ) != NULL )
		return( pcImage );
	pcImage->m->m_cThemeName = cName;
	// The application's own, for when no theme has it
	graphics::SVGImage* pcSVG = svg_from_resource( cName + ".svg" );
	if( pcSVG != NULL )
	{
		pcImage->m->Set( pcSVG );
		pcSVG->Release();
	}
	return( pcImage );
}

VectorImage* VectorImage::FromResource( const String& cName )
{
	graphics::SVGImage* pcSVG = svg_from_resource( cName );
	if( pcSVG == NULL )
		return( NULL );
	VectorImage* pcImage = new VectorImage( pcSVG );
	pcSVG->Release();
	return( pcImage );
}

String VectorImage::GetThemeName() const
{
	return( m->m_cThemeName );
}

graphics::SVGImage* VectorImage::GetSVG() const
{
	graphics::SVGImage* pcSVG = m->Get();
	if( pcSVG != NULL )
		pcSVG->Release();	// the cache, or this image, still holds one
	return( pcSVG );
}

void VectorImage::SetTint( const Color32_s& sTint )
{
	m->m_bTint = true;
	m->m_sTint = sTint;
}

void VectorImage::ClearTint()
{
	m->m_bTint = false;
}

bool VectorImage::HasTint() const
{
	return( m->m_bTint );
}

Color32_s VectorImage::GetTint() const
{
	return( m->m_sTint );
}

void VectorImage::SetMonochrome( bool bMonochrome )
{
	m->m_nMonochrome = bMonochrome ? 1 : 0;
}

bool VectorImage::IsMonochrome() const
{
	if( m->m_nMonochrome >= 0 )
		return( m->m_nMonochrome == 1 );
	graphics::SVGImage* pcSVG = m->Get();
	if( pcSVG == NULL )
		return( true );
	const bool bMono = pcSVG->IsMonochrome();
	pcSVG->Release();
	return( bMono );
}

void VectorImage::Draw( graphics::Graphics& cGraphics, const Rect& cDst, const graphics::Colour* pcTint, double vOpacity ) const
{
	graphics::SVGImage* pcSVG = m->Get();
	if( pcSVG == NULL )
		return;
	const bool bMono = ( m->m_nMonochrome >= 0 ) ? m->m_nMonochrome == 1 : pcSVG->IsMonochrome();
	graphics::Colour cTint;
	const graphics::Colour* pcUse = NULL;
	if( bMono || m->m_bTint )
	{
		if( m->m_bTint )
		{
			cTint = graphics::Colour( m->m_sTint.red / 255.0, m->m_sTint.green / 255.0, m->m_sTint.blue / 255.0, m->m_sTint.alpha / 255.0 );
			pcUse = &cTint;
		}
		else if( bMono && pcTint != NULL )
			pcUse = pcTint;
	}
	if( m->m_bGray )
	{
		if( bMono )
		{
			cTint = graphics::Colour( 0.5, 0.5, 0.5, pcUse != NULL ? pcUse->m_nAlpha : 1.0 );
			pcUse = &cTint;
		}
		else
			vOpacity *= 0.5;
	}
	pcSVG->Draw( cGraphics, cDst, pcUse, vOpacity );
	pcSVG->Release();
}

BitmapImage* VectorImage::ToBitmapImage( const IPoint& cSize, const graphics::Colour* pcTint ) const
{
	graphics::SVGImage* pcSVG = m->Get();
	if( pcSVG == NULL )
		return( NULL );
	graphics::Colour cTint;
	const graphics::Colour* pcUse = IsMonochrome() ? pcTint : NULL;
	if( m->m_bTint )
	{
		cTint = graphics::Colour( m->m_sTint.red / 255.0, m->m_sTint.green / 255.0, m->m_sTint.blue / 255.0, m->m_sTint.alpha / 255.0 );
		pcUse = &cTint;
	}
	BitmapImage* pcImage = pcSVG->ToBitmapImage( cSize, pcUse );
	pcSVG->Release();
	return( pcImage );
}

const String VectorImage::ImageType( void ) const
{
	return( "image/svg+xml" );
}

bool VectorImage::IsValid( void ) const
{
	graphics::SVGImage* pcSVG = m->Get();
	if( pcSVG == NULL )
		return( false );
	pcSVG->Release();
	return( true );
}

status_t VectorImage::Load( StreamableIO* pcSource, const String& cType )
{
	if( pcSource == NULL )
		return( -1 );
	std::vector<char> cData;
	char zBuffer[4096];
	ssize_t nRead;
	while( ( nRead = pcSource->Read( zBuffer, sizeof( zBuffer ) ) ) > 0 )
		cData.insert( cData.end(), zBuffer, zBuffer + nRead );
	if( cData.empty() )
		return( -1 );
	graphics::SVGImage* pcSVG = graphics::SVGImage::FromData( &cData[0], cData.size() );
	if( pcSVG == NULL )
		return( -1 );
	m->Set( pcSVG );
	pcSVG->Release();
	m->m_cThemeName = "";
	return( 0 );
}

status_t VectorImage::Save( StreamableIO* pcDest, const String& cType )
{
	const Point cSize = GetSize();
	BitmapImage* pcPixels = ToBitmapImage( IPoint( int( cSize.x + 0.5f ), int( cSize.y + 0.5f ) ) );
	if( pcPixels == NULL )
		return( -1 );
	const status_t nError = pcPixels->Save( pcDest, cType.empty() ? String( "image/png" ) : cType );
	delete pcPixels;
	return( nError );
}

void VectorImage::Draw( const Point& cPos, graphics::Graphics& cGraphics )
{
	const Point cSize = GetSize();
	Draw( Rect( 0.0f, 0.0f, cSize.x - 1.0f, cSize.y - 1.0f ), Rect( cPos.x, cPos.y, cPos.x + cSize.x - 1.0f, cPos.y + cSize.y - 1.0f ), cGraphics );
}

void VectorImage::Draw( const Rect& cSource, const Rect& cDest, graphics::Graphics& cGraphics )
{
	// cSource is a part of the image at GetSize(): scale the whole image
	// as cSource is scaled to cDest (the part outside isn't clipped)
	const Point cSize = GetSize();
	const float sx = ( cDest.Width() + 1.0f ) / std::max( 1.0f, cSource.Width() + 1.0f );
	const float sy = ( cDest.Height() + 1.0f ) / std::max( 1.0f, cSource.Height() + 1.0f );
	const Rect cWhole( cDest.left - cSource.left * sx, cDest.top - cSource.top * sy,
			   cDest.left + ( cSize.x - cSource.left ) * sx - 1.0f, cDest.top + ( cSize.y - cSource.top ) * sy - 1.0f );
	graphics::Colour cText( graphics::Colour::COL_TEXT );
	Draw( cGraphics, cWhole, &cText );
}

status_t VectorImage::SetSize( const Point& cSize )
{
	m->m_bSize = true;
	m->m_cSize = cSize;
	return( 0 );
}

Point VectorImage::GetSize( void ) const
{
	if( m->m_bSize )
		return( m->m_cSize );
	graphics::SVGImage* pcSVG = m->Get();
	if( pcSVG == NULL )
		return( Point( 16.0f, 16.0f ) );
	const Point cSize = pcSVG->GetSize();
	pcSVG->Release();
	return( cSize );
}

status_t VectorImage::ApplyFilter( const Message& cFilterData )
{
	switch( cFilterData.GetCode() )
	{
		case F_COLORIZE:
		{
			Color32_s sColour;
			if( cFilterData.FindColor32( "color", &sColour ) != 0 )
				return( -1 );
			SetTint( sColour );
			return( 0 );
		}
		case F_GRAY:
			m->m_bGray = true;
			return( 0 );
		default:
			return( -1 );
	}
}
