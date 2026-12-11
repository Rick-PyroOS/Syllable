#include "common.h"

#include <vector>
#include <graphics/svgimage.h>

/* The gallery's pictures are SVGs in its resources, drawn at the size asked
   for, so they are sharp at any size */
os::Image* GetImageFromResource( os::String zResource, os::Point size )
{
	os::File cSelf(open_image_file( get_image_id()));
	os::Resources cCol(&cSelf);
	os::ResStream *pcStream = cCol.GetResourceStream(zResource);
	if (pcStream == NULL)
		return NULL;

	std::vector<char> cData;
	char zBuffer[4096];
	ssize_t nRead;
	while ((nRead = pcStream->Read(zBuffer, sizeof(zBuffer))) > 0)
		cData.insert(cData.end(), zBuffer, zBuffer + nRead);
	delete (pcStream);
	if (cData.empty())
		return NULL;

	graphics::SVGImage* pcSVG = graphics::SVGImage::FromData(&cData[0], cData.size());
	if (pcSVG == NULL)
		return NULL;
	os::BitmapImage* pcImage = pcSVG->ToBitmapImage(os::IPoint(int(size.x), int(size.y)));
	pcSVG->Release();
	return (pcImage);
}

os::String g_cInitialTab;
