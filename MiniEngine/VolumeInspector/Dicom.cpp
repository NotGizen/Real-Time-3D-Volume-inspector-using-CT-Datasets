#include "Dicom.h"
#include <memory>
#include "gdcmImageReader.h"
#include "Utility.h"

void Dicom::Init()
{
    gdcm::ImageReader reader;
    reader.SetFileName("Assets/Dicom/Toshiba_Aquilion/1.2.392.200036.9116.2.6.1.48.1215708991.1267687886.898476.dcm");
    if (!reader.Read()) { LOG("GDCM: could not read file\n"); return; }

    const gdcm::Image& img = reader.GetImage();
    const unsigned int* d = img.GetDimensions();
    LOG("GDCM: %u x %u, slope %f, intercept %f\n",
        d[0], d[1], img.GetSlope(), img.GetIntercept());
}
