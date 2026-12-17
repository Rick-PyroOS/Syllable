/*  libos - os::LayoutBuilder, layouts written as they look
 *  Copyright (C) 2026 The Pyro team
 *
 *  This library is free software; you can redistribute it and/or
 *  modify it under the terms of version 2 of the GNU Library
 *  General Public License as published by the Free Software
 *  Foundation.
 */

#ifndef __F_GUI_LAYOUTBUILDER_H__
#define __F_GUI_LAYOUTBUILDER_H__

#include <vector>
#include <gui/layout.h>
#include <gui/view.h>
#include <gui/window.h>

namespace os
{

/** Layouts written as they look
 * \ingroup gui
 * \par Description:
 *	Calls chained in the shape of the window: a group holds views, glue
 *	and nested groups, grids and cards; End() goes back up a level.
 * \par Example:
 * \code
 *	LayoutBuilder::Group<>( pcWindow, VERTICAL )
 *		.SetInsets( LayoutBuilder::LOOK_INSETS )
 *		.AddGrid()
 *			.Add( new StringView( Rect(), "", "Name:" ), 0, 0 ).Add( pcName, 1, 0 )
 *			.Add( new StringView( Rect(), "", "Mail:" ), 0, 1 ).Add( pcMail, 1, 1 )
 *		.End()
 *		.AddGlue()
 *		.AddGroup( HORIZONTAL )
 *			.AddGlue()
 *			.Add( pcCancel )
 *			.Add( pcOk )
 *		.End();
 * \endcode
 *	The views need no frame or name; the layout sizes them.  A view that
 *	should grow where it would not (a button as wide as its column) gets
 *	View::SetExplicitMaxSize( Point( SIZE_UNLIMITED, SIZE_UNSET ) ).
 * \sa os::GroupLayout, os::GridLayout, os::CardLayout, View::SetLayout()
 *****************************************************************************/
namespace LayoutBuilder
{

/** Spacing or insets from the theme */
static const float LOOK_SPACING = -1.0f;
static const float LOOK_INSETS = -1.0f;

template<typename Parent> class Group;
template<typename Parent> class Grid;
template<typename Parent> class Cards;

/** The parent of a builder at the top */
class None {};

/** What the builders share: the nested builders they made (deleted with
 *  them), and the parent End() goes back to */
template<typename Parent>
class Base
{
public:
	Base() : m_pcParent( NULL ) {}
	virtual ~Base()
	{
		for( size_t i = 0; i < m_cNested.size(); ++i )
			delete m_cNested[i];
	}
	/** Back to the builder this one was added to */
	Parent& End() { return *m_pcParent; }

	class Nested { public: virtual ~Nested() {} };
	template<typename T> T* _Keep( T* pcBuilder ) { m_cNested.push_back( new Holder<T>( pcBuilder ) ); return pcBuilder; }
	Parent* m_pcParent;

private:
	template<typename T> class Holder : public Nested
	{
	public:
		Holder( T* p ) : m_p( p ) {}
		~Holder() { delete m_p; }
		T* m_p;
	};
	std::vector<Nested*> m_cNested;
	Base( const Base& );
	Base& operator=( const Base& );
};

/** A row or a column (os::GroupLayout) */
template<typename Parent = None>
class Group : public Base<Parent>
{
public:
	typedef Group<Parent> This;

	/** A new group, to add to a layout with GetLayout() */
	Group( orientation eOrientation = VERTICAL, float vSpacing = LOOK_SPACING )
		: m_pcLayout( new GroupLayout( eOrientation, vSpacing ) ) {}
	/** The layout of pcView's children */
	Group( View* pcView, orientation eOrientation = VERTICAL, float vSpacing = LOOK_SPACING )
		: m_pcLayout( new GroupLayout( eOrientation, vSpacing ) ) { pcView->SetLayout( m_pcLayout ); }
	/** The layout of a window's content */
	Group( Window* pcWindow, orientation eOrientation = VERTICAL, float vSpacing = LOOK_SPACING )
		: m_pcLayout( new GroupLayout( eOrientation, vSpacing ) ) { pcWindow->GetContentView()->SetLayout( m_pcLayout ); }
	/** More of a group that exists */
	Group( GroupLayout* pcLayout ) : m_pcLayout( pcLayout ) {}

	This& Add( View* pcView, float vWeight = 1.0f ) { m_pcLayout->AddView( pcView, vWeight ); return *this; }
	This& Add( LayoutItem* pcItem, float vWeight = 1.0f ) { m_pcLayout->AddItem( pcItem, vWeight ); return *this; }
	This& AddGlue( float vWeight = 1.0f ) { m_pcLayout->AddItem( Layout::CreateGlue(), vWeight ); return *this; }
	This& AddStrut( float vSize ) { m_pcLayout->AddItem( Layout::CreateStrut( vSize ), 0.0f ); return *this; }

	Group<This>& AddGroup( orientation eOrientation, float vSpacing = LOOK_SPACING, float vWeight = 1.0f )
	{
		Group<This>* p = this->_Keep( new Group<This>( eOrientation, vSpacing ) );
		p->m_pcParent = this;
		m_pcLayout->AddItem( p->GetLayout(), vWeight );
		return *p;
	}
	Grid<This>& AddGrid( float vHSpacing = LOOK_SPACING, float vVSpacing = LOOK_SPACING, float vWeight = 1.0f );
	Cards<This>& AddCards( float vWeight = 1.0f );

	This& SetInsets( float vAll ) { m_pcLayout->SetInsets( vAll ); return *this; }
	This& SetInsets( float l, float t, float r, float b ) { m_pcLayout->SetInsets( l, t, r, b ); return *this; }
	This& SetSpacing( float vSpacing ) { m_pcLayout->SetSpacing( vSpacing ); return *this; }
	/** The last thing added: its explicit sizes and alignment */
	This& SetExplicitMaxSize( const Point& c ) { _Last()->SetExplicitMaxSize( c ); return *this; }
	This& SetExplicitMinSize( const Point& c ) { _Last()->SetExplicitMinSize( c ); return *this; }
	This& SetExplicitAlignment( const LayoutAlignment& c ) { _Last()->SetExplicitAlignment( c ); return *this; }

	GroupLayout* GetLayout() const { return m_pcLayout; }
	This& GetLayout( GroupLayout** ppcLayout ) { *ppcLayout = m_pcLayout; return *this; }

private:
	LayoutItem* _Last() const { return m_pcLayout->GetItemAt( m_pcLayout->GetItemCount() - 1 ); }
	GroupLayout* m_pcLayout;
};

/** Rows and columns (os::GridLayout) */
template<typename Parent = None>
class Grid : public Base<Parent>
{
public:
	typedef Grid<Parent> This;

	Grid( float vHSpacing = LOOK_SPACING, float vVSpacing = LOOK_SPACING )
		: m_pcLayout( new GridLayout( vHSpacing, vVSpacing ) ) {}
	Grid( View* pcView, float vHSpacing = LOOK_SPACING, float vVSpacing = LOOK_SPACING )
		: m_pcLayout( new GridLayout( vHSpacing, vVSpacing ) ) { pcView->SetLayout( m_pcLayout ); }
	Grid( Window* pcWindow, float vHSpacing = LOOK_SPACING, float vVSpacing = LOOK_SPACING )
		: m_pcLayout( new GridLayout( vHSpacing, vVSpacing ) ) { pcWindow->GetContentView()->SetLayout( m_pcLayout ); }
	Grid( GridLayout* pcLayout ) : m_pcLayout( pcLayout ) {}

	This& Add( View* pcView, int nColumn, int nRow, int nColumnSpan = 1, int nRowSpan = 1 )
	{ m_pcLayout->AddView( pcView, nColumn, nRow, nColumnSpan, nRowSpan ); return *this; }
	This& Add( LayoutItem* pcItem, int nColumn, int nRow, int nColumnSpan = 1, int nRowSpan = 1 )
	{ m_pcLayout->AddItem( pcItem, nColumn, nRow, nColumnSpan, nRowSpan ); return *this; }
	This& AddGlue( int nColumn, int nRow, int nColumnSpan = 1, int nRowSpan = 1 )
	{ m_pcLayout->AddItem( Layout::CreateGlue(), nColumn, nRow, nColumnSpan, nRowSpan ); return *this; }

	Group<This>& AddGroup( orientation eOrientation, int nColumn, int nRow, int nColumnSpan = 1, int nRowSpan = 1,
						   float vSpacing = LOOK_SPACING )
	{
		Group<This>* p = this->_Keep( new Group<This>( eOrientation, vSpacing ) );
		p->m_pcParent = this;
		m_pcLayout->AddItem( p->GetLayout(), nColumn, nRow, nColumnSpan, nRowSpan );
		return *p;
	}
	Grid<This>& AddGrid( int nColumn, int nRow, int nColumnSpan = 1, int nRowSpan = 1,
						 float vHSpacing = LOOK_SPACING, float vVSpacing = LOOK_SPACING )
	{
		Grid<This>* p = this->_Keep( new Grid<This>( vHSpacing, vVSpacing ) );
		p->m_pcParent = this;
		m_pcLayout->AddItem( p->GetLayout(), nColumn, nRow, nColumnSpan, nRowSpan );
		return *p;
	}

	This& SetColumnWeight( int nColumn, float vWeight ) { m_pcLayout->SetColumnWeight( nColumn, vWeight ); return *this; }
	This& SetRowWeight( int nRow, float vWeight ) { m_pcLayout->SetRowWeight( nRow, vWeight ); return *this; }
	This& SetInsets( float vAll ) { m_pcLayout->SetInsets( vAll ); return *this; }
	This& SetInsets( float l, float t, float r, float b ) { m_pcLayout->SetInsets( l, t, r, b ); return *this; }
	This& SetSpacing( float vH, float vV ) { m_pcLayout->SetSpacing( vH, vV ); return *this; }

	GridLayout* GetLayout() const { return m_pcLayout; }
	This& GetLayout( GridLayout** ppcLayout ) { *ppcLayout = m_pcLayout; return *this; }

private:
	GridLayout* m_pcLayout;
};

/** One at a time (os::CardLayout) */
template<typename Parent = None>
class Cards : public Base<Parent>
{
public:
	typedef Cards<Parent> This;

	Cards() : m_pcLayout( new CardLayout() ) {}
	Cards( View* pcView ) : m_pcLayout( new CardLayout() ) { pcView->SetLayout( m_pcLayout ); }
	Cards( CardLayout* pcLayout ) : m_pcLayout( pcLayout ) {}

	This& Add( View* pcView ) { m_pcLayout->AddView( pcView ); return *this; }
	This& Add( LayoutItem* pcItem ) { m_pcLayout->AddItem( pcItem ); return *this; }
	Group<This>& AddGroup( orientation eOrientation, float vSpacing = LOOK_SPACING )
	{
		Group<This>* p = this->_Keep( new Group<This>( eOrientation, vSpacing ) );
		p->m_pcParent = this;
		m_pcLayout->AddItem( p->GetLayout() );
		return *p;
	}
	Grid<This>& AddGrid( float vHSpacing = LOOK_SPACING, float vVSpacing = LOOK_SPACING )
	{
		Grid<This>* p = this->_Keep( new Grid<This>( vHSpacing, vVSpacing ) );
		p->m_pcParent = this;
		m_pcLayout->AddItem( p->GetLayout() );
		return *p;
	}
	This& SetVisibleItem( int nIndex ) { m_pcLayout->SetVisibleItem( nIndex ); return *this; }

	CardLayout* GetLayout() const { return m_pcLayout; }
	This& GetLayout( CardLayout** ppcLayout ) { *ppcLayout = m_pcLayout; return *this; }

private:
	CardLayout* m_pcLayout;
};

template<typename Parent>
Grid<Group<Parent> >& Group<Parent>::AddGrid( float vHSpacing, float vVSpacing, float vWeight )
{
	Grid<This>* p = this->_Keep( new Grid<This>( vHSpacing, vVSpacing ) );
	p->m_pcParent = this;
	m_pcLayout->AddItem( p->GetLayout(), vWeight );
	return *p;
}

template<typename Parent>
Cards<Group<Parent> >& Group<Parent>::AddCards( float vWeight )
{
	Cards<This>* p = this->_Keep( new Cards<This>() );
	p->m_pcParent = this;
	m_pcLayout->AddItem( p->GetLayout(), vWeight );
	return *p;
}

}	// namespace LayoutBuilder
}	// namespace os

#endif	// __F_GUI_LAYOUTBUILDER_H__
