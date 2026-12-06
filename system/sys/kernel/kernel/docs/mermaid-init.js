/*
 *  Draws the Mermaid diagrams in the kernel's system call documentation.
 *
 *  The \mermaid ... \endmermaid alias (syscalls.dox) writes each diagram as
 *  <pre class="mermaid"> with this script after it.  The script is a
 *  module, so a page runs it once however many diagrams it has, after the
 *  page has loaded.  Mermaid itself comes from the CDN; with no network (or
 *  in Webster, which runs no modules) the diagrams stay as their source
 *  text, which is meant to be readable on its own.
 *
 *  The look follows the page.  On the website's dark theme (sb docs:
 *  release/make-docs.sh with website/docs-theme/api.css) the diagrams take
 *  the site's colours; on Doxygen's own light pages (doxygen syscalls.dox, the
 *  image's /documentation/developer) Mermaid's default.  The few styles for
 *  the <pre> are put in from here, not a stylesheet: make-docs.sh sets its
 *  own HTML_EXTRA_STYLESHEET, which replaces the Doxyfile's.
 *
 *  To draw them offline, put mermaid.esm.min.mjs and its chunks next to
 *  the HTML and change MERMAID_URL to "./mermaid.esm.min.mjs".
 */
const MERMAID_URL = "https://cdn.jsdelivr.net/npm/mermaid@11/dist/mermaid.esm.min.mjs";

/* website/docs-theme/api.css (website/assets/css/main.css :root) */
const PYRO = {
	background: "#121214",
	panel: "#1a1a1d",
	box: "#2a2a2f",
	border: "#33333a",
	text: "#e7e6e3",
	muted: "#a3a2a8",
	heading: "#fdf0c4",
	accent: "#ff7a3c",
	red: "#e8432e",
	deep: "#4a1418"
};

/* True when the page's background is dark (the site's theme) */
function page_is_dark()
{
	const m = getComputedStyle( document.body ).backgroundColor.match( /\d+/g );
	if( !m || m.length < 3 )
		return false;
	return ( 0.299 * m[0] + 0.587 * m[1] + 0.114 * m[2] ) < 96;
}

function add_style( dark )
{
	const style = document.createElement( "style" );
	style.textContent =
		"pre.mermaid { background: none; border: 1px dashed " + ( dark ? PYRO.border : "#c0c0c0" ) + ";" +
		" padding: 8px; overflow-x: auto; }\n" +
		"pre.mermaid[data-processed=\"true\"] { border: none; text-align: center; }\n";
	document.head.appendChild( style );
}

const blocks = document.querySelectorAll( "pre.mermaid" );
if( blocks.length > 0 )
{
	const dark = page_is_dark();
	add_style( dark );
	import( MERMAID_URL ).then( ( module ) =>
	{
		const mermaid = module.default;
		const config = {
			startOnLoad: false,
			/* each diagram its own id (mermaid-0, -1, ...); the default, from
			   the clock, can give two diagrams the same one */
			deterministicIds: true,
			securityLevel: "strict",
			theme: "default"
		};
		if( dark )
		{
			config.theme = "base";
			config.themeVariables = {
				darkMode: true,
				background: PYRO.background,
				fontFamily: "-apple-system, BlinkMacSystemFont, \"Segoe UI\", Inter, Roboto, \"Helvetica Neue\", Arial, sans-serif",
				primaryColor: PYRO.box,
				primaryTextColor: PYRO.text,
				primaryBorderColor: PYRO.accent,
				secondaryColor: PYRO.panel,
				secondaryTextColor: PYRO.text,
				secondaryBorderColor: PYRO.border,
				tertiaryColor: PYRO.panel,
				tertiaryTextColor: PYRO.text,
				tertiaryBorderColor: PYRO.border,
				lineColor: PYRO.muted,
				textColor: PYRO.text,
				mainBkg: PYRO.box,
				nodeBorder: PYRO.accent,
				clusterBkg: PYRO.panel,
				clusterBorder: PYRO.border,
				edgeLabelBackground: PYRO.panel,
				titleColor: PYRO.heading,
				noteBkgColor: PYRO.deep,
				noteTextColor: PYRO.heading,
				noteBorderColor: PYRO.red,
				actorBkg: PYRO.box,
				actorBorder: PYRO.accent,
				actorTextColor: PYRO.text,
				actorLineColor: PYRO.muted,
				signalColor: PYRO.text,
				signalTextColor: PYRO.text,
				labelBoxBkgColor: PYRO.panel,
				labelBoxBorderColor: PYRO.border,
				labelTextColor: PYRO.text,
				loopTextColor: PYRO.text,
				activationBkgColor: PYRO.panel,
				sequenceNumberColor: PYRO.background
			};
		}
		mermaid.initialize( config );
		mermaid.run( { nodes: blocks } );
	} ).catch( () =>
	{
		/* Offline: leave the source showing */
	} );
}
