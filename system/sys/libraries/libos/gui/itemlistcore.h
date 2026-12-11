/*  libos - ItemList's row offsets and selection (not a public header)
 *  Copyright (C) 2026 The Pyro developers
 *
 *  This library is free software; you can redistribute it and/or
 *  modify it under the terms of version 2 of the GNU Library
 *  General Public License as published by the Free Software
 *  Foundation.
 */

#ifndef __F_GUI_ITEMLISTCORE_H__
#define __F_GUI_ITEMLISTCORE_H__

// Plain C++ (no libos types), so it is tested and benchmarked on the host
// (gui/tests/host).
//
// RowOffsets: every row is one of two heights, a row or a section header.
// Only the section indices are stored (sorted), so a row's y is
//     i * row + (sections before i) * (section - row)
// a binary search over the sections, and the row at y is a binary search
// over i.  A model with no sections is pure arithmetic.  Nothing is stored
// per row.
//
// ItemSelection: the selected rows (one bit each), the current row (the
// keyboard's) and the anchor for Shift-extends, kept right across inserts
// and removes.

#include <algorithm>
#include <ctype.h>
#include <functional>
#include <vector>

namespace os
{
namespace itemlist
{

class RowOffsets
{
public:
	typedef std::function<bool( int )> IsSection;

	RowOffsets() : m_nCount( 0 ), m_vRow( 20.0 ), m_vSection( 24.0 ) {}

	void SetHeights( double vRow, double vSection )
	{
		m_vRow = vRow;
		m_vSection = vSection;
	}
	double RowHeight() const { return m_vRow; }
	double SectionHeight() const { return m_vSection; }

	// Everything changed: n rows; fnIsSection empty means no sections
	void Reset( int nCount, const IsSection& fnIsSection )
	{
		m_nCount = nCount;
		m_cSections.clear();
		if( fnIsSection )
		{
			for( int i = 0; i < nCount; ++i )
				if( fnIsSection( i ) )
					m_cSections.push_back( i );
		}
	}

	// Rows inserted at nFirst (fnIsSection asks about the new ones)
	void Inserted( int nFirst, int nCount, const IsSection& fnIsSection )
	{
		std::vector<int>::iterator it = std::lower_bound( m_cSections.begin(), m_cSections.end(), nFirst );
		for( std::vector<int>::iterator j = it; j != m_cSections.end(); ++j )
			*j += nCount;
		std::vector<int> cNew;
		if( fnIsSection )
			for( int i = nFirst; i < nFirst + nCount; ++i )
				if( fnIsSection( i ) )
					cNew.push_back( i );
		m_cSections.insert( it, cNew.begin(), cNew.end() );
		m_nCount += nCount;
	}

	void Removed( int nFirst, int nCount )
	{
		std::vector<int>::iterator a = std::lower_bound( m_cSections.begin(), m_cSections.end(), nFirst );
		std::vector<int>::iterator b = std::lower_bound( a, m_cSections.end(), nFirst + nCount );
		for( std::vector<int>::iterator j = b; j != m_cSections.end(); ++j )
			*j -= nCount;
		m_cSections.erase( a, b );
		m_nCount -= nCount;
	}

	// Rows changed in place: a row may have become a section or back
	void Changed( int nFirst, int nCount, const IsSection& fnIsSection )
	{
		Removed( nFirst, nCount );
		Inserted( nFirst, nCount, fnIsSection );
	}

	int Count() const { return m_nCount; }
	int SectionCount() const { return m_cSections.size(); }
	bool IsSectionRow( int i ) const { return std::binary_search( m_cSections.begin(), m_cSections.end(), i ); }
	const std::vector<int>& Sections() const { return m_cSections; }
	double Height( int i ) const { return IsSectionRow( i ) ? m_vSection : m_vRow; }

	// The y of row i's top (i == Count() gives the total)
	double Offset( int i ) const
	{
		int nSections = std::lower_bound( m_cSections.begin(), m_cSections.end(), i ) - m_cSections.begin();
		return i * m_vRow + nSections * ( m_vSection - m_vRow );
	}
	double Total() const { return Offset( m_nCount ); }

	// The row at y, clamped to [0, Count() - 1]; -1 if empty
	int IndexAt( double vY ) const
	{
		if( m_nCount == 0 )
			return -1;
		if( vY <= 0.0 )
			return 0;
		if( m_cSections.empty() )
			return std::min( m_nCount - 1, ( int )( vY / m_vRow ) );
		// The last row whose top is <= y
		int lo = 0, hi = m_nCount - 1;
		while( lo < hi )
		{
			int mid = lo + ( hi - lo + 1 ) / 2;
			if( Offset( mid ) <= vY )
				lo = mid;
			else
				hi = mid - 1;
		}
		return lo;
	}

private:
	int m_nCount;
	double m_vRow, m_vSection;
	std::vector<int> m_cSections;
};

// Items laid out as tiles, nColumns to a visual row, wrapping; a section
// header takes a whole visual row and starts a new one.  Built from a
// RowOffsets' sections in O(sections): one "run" of items per gap between
// sections, so finding an item's place or the item at a point is a
// binary search over the runs.
class GridLayout
{
public:
	GridLayout() : m_nCount( 0 ), m_nColumns( 1 ), m_vRow( 100.0 ), m_vSection( 24.0 ) {}

	void Build( const RowOffsets& cRows, int nColumns, double vRow, double vSection )
	{
		m_nCount = cRows.Count();
		m_nColumns = std::max( 1, nColumns );
		m_vRow = vRow;
		m_vSection = vSection;
		m_cSections = cRows.Sections();
		m_cRuns.clear();
		Run sRun;
		sRun.nFirst = 0;
		sRun.vTop = 0.0;
		for( size_t k = 0; k <= m_cSections.size(); ++k )
		{
			int nEnd = k < m_cSections.size() ? m_cSections[k] : m_nCount;
			sRun.nCount = nEnd - sRun.nFirst;
			m_cRuns.push_back( sRun );
			// The section header after this run, then the next run
			double vSectionTop = sRun.vTop + Rows( sRun ) * m_vRow;
			sRun.nFirst = nEnd + 1;
			sRun.vTop = vSectionTop + m_vSection;
		}
	}

	int Columns() const { return m_nColumns; }
	double RowHeight() const { return m_vRow; }
	int Count() const { return m_nCount; }
	bool IsSection( int i ) const { return std::binary_search( m_cSections.begin(), m_cSections.end(), i ); }
	double Height( int i ) const { return IsSection( i ) ? m_vSection : m_vRow; }

	// The y of the top of item i's visual row
	double Offset( int i ) const
	{
		int k = SectionsBefore( i );
		if( IsSection( i ) )
			return m_cRuns[k + 1].vTop - m_vSection;
		const Run& r = m_cRuns[k];
		return r.vTop + ( ( i - r.nFirst ) / m_nColumns ) * m_vRow;
	}
	double Total() const
	{
		const Run& r = m_cRuns.back();
		return r.vTop + Rows( r ) * m_vRow;
	}
	// Item i's column (0 for a section)
	int Column( int i ) const
	{
		if( IsSection( i ) )
			return 0;
		const Run& r = m_cRuns[SectionsBefore( i )];
		return ( i - r.nFirst ) % m_nColumns;
	}
	// The last item on item i's visual row
	int RowEnd( int i ) const
	{
		if( IsSection( i ) )
			return i;
		const Run& r = m_cRuns[SectionsBefore( i )];
		int nRowStart = r.nFirst + ( ( i - r.nFirst ) / m_nColumns ) * m_nColumns;
		return std::min( nRowStart + m_nColumns - 1, r.nFirst + r.nCount - 1 );
	}

	// The first item on the visual row at y, clamped to [0, Count() - 1];
	// -1 if empty
	int IndexAt( double vY ) const
	{
		if( m_nCount == 0 )
			return -1;
		// The last run whose section header (or, for the first, its top) is <= y
		int lo = 0, hi = m_cRuns.size() - 1;
		while( lo < hi )
		{
			int mid = lo + ( hi - lo + 1 ) / 2;
			if( m_cRuns[mid].vTop - m_vSection <= vY )
				lo = mid;
			else
				hi = mid - 1;
		}
		const Run& r = m_cRuns[lo];
		if( lo > 0 && vY < r.vTop )
			return r.nFirst - 1;		// the section header
		if( r.nCount == 0 )
			return lo > 0 ? r.nFirst - 1 : std::min( 0, m_nCount - 1 );
		int nRow = vY < r.vTop ? 0 : ( int )( ( vY - r.vTop ) / m_vRow );
		nRow = std::min( nRow, Rows( r ) - 1 );
		return r.nFirst + nRow * m_nColumns;
	}
	// The item at column nColumn of the visual row at y, or -1 (past the
	// end of a short row, or outside the columns)
	int IndexAt( double vY, int nColumn ) const
	{
		int i = IndexAt( vY );
		if( i < 0 || IsSection( i ) )
			return i;
		if( nColumn < 0 || nColumn >= m_nColumns || i + nColumn > RowEnd( i ) )
			return -1;
		return i + nColumn;
	}

	// The item one visual row up or down in the same column, crossing
	// section headers (to the nearest column in a shorter row); -1 at the
	// top or bottom
	int Above( int i ) const
	{
		int k = SectionsBefore( i );
		int nColumn = Column( i );
		if( !IsSection( i ) && i - m_cRuns[k].nFirst >= m_nColumns )
			return i - m_nColumns;
		for( int j = k - ( IsSection( i ) ? 0 : 1 ); j >= 0; --j )
		{
			const Run& r = m_cRuns[j];
			if( r.nCount == 0 )
				continue;
			int nLastRow = r.nFirst + ( ( r.nCount - 1 ) / m_nColumns ) * m_nColumns;
			return std::min( nLastRow + nColumn, r.nFirst + r.nCount - 1 );
		}
		return -1;
	}
	int Below( int i ) const
	{
		int k = SectionsBefore( i );
		int nColumn = Column( i );
		if( !IsSection( i ) )
		{
			const Run& r = m_cRuns[k];
			int p = i - r.nFirst;
			if( p + m_nColumns < r.nCount )
				return i + m_nColumns;
			if( p / m_nColumns < Rows( r ) - 1 )
				return r.nFirst + r.nCount - 1;		// a shorter last row
		}
		for( size_t j = k + 1; j < m_cRuns.size(); ++j )
		{
			const Run& r = m_cRuns[j];
			if( r.nCount > 0 )
				return r.nFirst + std::min( nColumn, r.nCount - 1 );
		}
		return -1;
	}

private:
	struct Run
	{
		int nFirst;
		int nCount;
		double vTop;	// the top of its first row of tiles
	};
	int Rows( const Run& r ) const { return ( r.nCount + m_nColumns - 1 ) / m_nColumns; }
	int SectionsBefore( int i ) const { return std::lower_bound( m_cSections.begin(), m_cSections.end(), i ) - m_cSections.begin(); }

	int m_nCount;
	int m_nColumns;
	double m_vRow, m_vSection;
	std::vector<int> m_cSections;
	std::vector<Run> m_cRuns;
};

class ItemSelection
{
public:
	ItemSelection() : m_bMulti( false ), m_nCurrent( -1 ), m_nAnchor( -1 ), m_nSelected( 0 ) {}

	void SetMulti( bool bMulti )
	{
		m_bMulti = bMulti;
		if( !bMulti && m_nSelected > 1 )
		{
			int n = m_nCurrent;
			Clear();
			if( n >= 0 )
				Select( n );
		}
	}
	bool IsMulti() const { return m_bMulti; }

	void Reset( int nCount )
	{
		m_cBits.assign( nCount, false );
		m_nCurrent = m_nAnchor = -1;
		m_nSelected = 0;
	}

	void Inserted( int nFirst, int nCount )
	{
		m_cBits.insert( m_cBits.begin() + nFirst, nCount, false );
		if( m_nCurrent >= nFirst )
			m_nCurrent += nCount;
		if( m_nAnchor >= nFirst )
			m_nAnchor += nCount;
	}

	void Removed( int nFirst, int nCount )
	{
		for( int i = nFirst; i < nFirst + nCount; ++i )
			if( m_cBits[i] )
				m_nSelected--;
		m_cBits.erase( m_cBits.begin() + nFirst, m_cBits.begin() + nFirst + nCount );
		m_nCurrent = _Shift( m_nCurrent, nFirst, nCount );
		m_nAnchor = _Shift( m_nAnchor, nFirst, nCount );
	}

	int Count() const { return m_cBits.size(); }
	int SelectedCount() const { return m_nSelected; }
	int Current() const { return m_nCurrent; }
	int Anchor() const { return m_nAnchor; }
	bool IsSelected( int i ) const { return i >= 0 && i < ( int )m_cBits.size() && m_cBits[i]; }

	// The first selected row, or -1
	int First() const
	{
		if( m_nSelected == 0 )
			return -1;
		for( size_t i = 0; i < m_cBits.size(); ++i )
			if( m_cBits[i] )
				return i;
		return -1;
	}

	void GetSelected( std::vector<int>* pcOut ) const
	{
		pcOut->clear();
		for( size_t i = 0; i < m_cBits.size() && ( int )pcOut->size() < m_nSelected; ++i )
			if( m_cBits[i] )
				pcOut->push_back( i );
	}

	void Clear()
	{
		if( m_nSelected > 0 )
			std::fill( m_cBits.begin(), m_cBits.end(), false );
		m_nSelected = 0;
	}

	// Only this row; it becomes current and the anchor
	void Select( int i )
	{
		Clear();
		_Set( i, true );
		m_nCurrent = m_nAnchor = i;
	}

	// Ctrl+click: flip one row (multi), else Select()
	void Toggle( int i )
	{
		if( !m_bMulti )
		{
			Select( i );
			return;
		}
		_Set( i, !IsSelected( i ) );
		m_nCurrent = m_nAnchor = i;
	}

	// Shift: from the anchor to i (multi), else Select()
	void ExtendTo( int i )
	{
		if( !m_bMulti || m_nAnchor < 0 )
		{
			Select( i );
			return;
		}
		Clear();
		int a = std::min( m_nAnchor, i ), b = std::max( m_nAnchor, i );
		for( int j = a; j <= b; ++j )
			_Set( j, true );
		m_nCurrent = i;
	}

	void SelectAll()
	{
		if( !m_bMulti )
			return;
		std::fill( m_cBits.begin(), m_cBits.end(), true );
		m_nSelected = m_cBits.size();
	}

	// Unselect one row (a section, or a disabled row)
	void Unselect( int i ) { _Set( i, false ); }
	// Add i to the selection, leaving the rest and the current row
	void Add( int i ) { _Set( i, true ); }

	void SetCurrent( int i ) { m_nCurrent = i; }

private:
	void _Set( int i, bool b )
	{
		if( i < 0 || i >= ( int )m_cBits.size() || m_cBits[i] == b )
			return;
		m_cBits[i] = b;
		m_nSelected += b ? 1 : -1;
	}
	static int _Shift( int n, int nFirst, int nCount )
	{
		if( n < nFirst )
			return n;
		if( n < nFirst + nCount )
			return -1;
		return n - nCount;
	}

	bool m_bMulti;
	int m_nCurrent, m_nAnchor;
	int m_nSelected;
	std::vector<bool> m_cBits;
};

// The next row from nFrom in direction nDir (+1/-1) that fnSelectable
// accepts, at most nSteps of them away; nFrom itself if none.  nFrom -1
// with nDir +1 starts before the first row.
inline int next_selectable( int nFrom, int nDir, int nSteps, int nCount, const std::function<bool( int )>& fnSelectable )
{
	int nBest = nFrom;
	int i = nFrom;
	for( int nFound = 0; nFound < nSteps; )
	{
		i += nDir;
		if( i < 0 || i >= nCount )
			break;
		if( fnSelectable( i ) )
		{
			nBest = i;
			nFound++;
		}
	}
	return nBest;
}

// Compares the way people read: runs of digits by their value, the rest
// without case ("file9" < "file10", "9 KB" < "10 KB")
inline int natural_compare( const char* a, const char* b )
{
	while( *a != 0 && *b != 0 )
	{
		if( isdigit( ( unsigned char )*a ) && isdigit( ( unsigned char )*b ) )
		{
			while( *a == '0' )
				a++;
			while( *b == '0' )
				b++;
			const char* pa = a;
			const char* pb = b;
			while( isdigit( ( unsigned char )*pa ) )
				pa++;
			while( isdigit( ( unsigned char )*pb ) )
				pb++;
			if( pa - a != pb - b )
				return ( pa - a ) < ( pb - b ) ? -1 : 1;
			for( ; a < pa; a++, b++ )
				if( *a != *b )
					return *a < *b ? -1 : 1;
			continue;
		}
		int ca = tolower( ( unsigned char )*a );
		int cb = tolower( ( unsigned char )*b );
		if( ca != cb )
			return ca < cb ? -1 : 1;
		a++;
		b++;
	}
	if( *a == 0 && *b == 0 )
		return 0;
	return *a == 0 ? -1 : 1;
}


} // namespace itemlist
} // namespace os

#endif
