#ifndef __THEME__H__
#define __THEME__H__

#include <graphics/svgimage.h>
#include <util/string.h>
#include <util/appserverconfig.h>

using namespace os;

namespace os{
    class Theme{
        char* THEMES_DIR = "/system/config/themes";
        char* FALLBACK_THEME = "Pyro";
        
        public:
            graphics::SVGImage* GetThemeGlyph(const os::String& cName ){
                graphics::SVGImage* pcGlyph = NULL;
                os::String cTheme = GetThemeName();
                if( cTheme != "" )
                    pcGlyph = graphics::SVGImage::Load( os::String( THEMES_DIR ) + "/" + cTheme + "/controls/" + cName + ".svg" );
                if( pcGlyph == NULL && cTheme != FALLBACK_THEME )
                    pcGlyph = graphics::SVGImage::Load( os::String( THEMES_DIR ) + "/" + FALLBACK_THEME + "/controls/" + cName + ".svg" );
                if( pcGlyph == NULL )
                    return( NULL );
                return pcGlyph;
            }

            os::String GetThemeName()
            {
                os::AppserverConfig cConfig;
                os::String theme = cConfig.GetTheme();
                return theme;
            }

            bool IsDarkMode(){
                os::AppserverConfig cConfig;
                return cConfig.GetThemeMode() == "dark";
            }

            static os::Theme* GetInstance(){
                return new os::Theme();
            }
    };
}



#endif
