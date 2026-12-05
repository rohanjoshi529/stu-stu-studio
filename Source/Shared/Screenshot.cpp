#include "Screenshot.h"
#include "Branding.h"
#include "Theme.h"

namespace stu::shot
{
//==============================================================================
juce::Image imageFromGLPixels (const GLPixels& px)
{
    if (! px.isValid())
        return {};

    juce::Image image (juce::Image::ARGB, px.width, px.height, false, juce::SoftwareImageType());
    const juce::Image::BitmapData bitmap (image, juce::Image::BitmapData::writeOnly);

    for (int y = 0; y < px.height; ++y)
    {
        const auto* src = px.rgba.data() + (size_t) (px.height - 1 - y) * (size_t) px.width * 4;   // OpenGL: bottom row first
        auto* dest = bitmap.getLinePointer (y);

        for (int x = 0; x < px.width; ++x, src += 4, dest += bitmap.pixelStride)
            reinterpret_cast<juce::PixelARGB*> (dest)->setARGB (255, src[0], src[1], src[2]);
    }

    return image;
}

//==============================================================================
juce::String footerBrand()
{
    return juce::String (branding::pluginName) + juce::String::fromUTF8 (" \xc2\xb7 ") + branding::designedBy;
}

juce::String footerDetails (const FooterInfo& info)
{
    const auto number = [] (float v, float below, const char* unit)
    {
        return v > below ? juce::String (v, 1) + " " + unit : juce::String ("-- ") + unit;
    };

    return info.time.formatted ("%Y-%m-%d %H:%M:%S")
         + "   Integrated " + number (info.integratedLufs, -70.0f, "LUFS")
         + "   True peak " + number (info.truePeakDb, -99.0f, "dBTP")
         + (info.note.isNotEmpty() ? "   " + info.note : juce::String());
}

int footerHeightFor (float footerScale)
{
    return juce::jmax (12, juce::roundToInt (26.0f * footerScale));
}

juce::Image compose (const juce::Image& window, const juce::Image& stage, juce::Rectangle<int> stageArea,
                     bool footer, const FooterInfo& info, float footerScale)
{
    if (! window.isValid())
        return {};

    const int footerH = footer ? footerHeightFor (footerScale) : 0;
    juce::Image out (juce::Image::ARGB, window.getWidth(), window.getHeight() + footerH, false, juce::SoftwareImageType());
    juce::Graphics g (out);
    g.fillAll (Colours::background);
    g.drawImageAt (window, 0, 0);

    stageArea = stageArea.getIntersection (window.getBounds());

    if (stage.isValid() && ! stageArea.isEmpty())
    {
        g.setImageResamplingQuality (juce::Graphics::highResamplingQuality);
        g.drawImage (stage, stageArea.toFloat(), juce::RectanglePlacement::stretchToFit);
    }

    if (footerH > 0)
    {
        auto strip = juce::Rectangle<int> (0, window.getHeight(), out.getWidth(), footerH);
        g.setColour (Colours::header);
        g.fillRect (strip);
        g.setColour (Colours::panelOutline);
        g.fillRect (strip.removeFromTop (juce::jmax (1, juce::roundToInt (footerScale))));

        auto area = strip.reduced (juce::roundToInt (10.0f * footerScale), 0);
        const float h = (float) strip.getHeight();
        Theme::drawLogo (g, area.removeFromLeft (juce::roundToInt (h * 0.8f)).toFloat().reduced (h * 0.12f));
        area.removeFromLeft (juce::roundToInt (6.0f * footerScale));

        const auto brandFont = Theme::font (h * 0.48f, true);
        const auto brand = footerBrand();
        const int brandW = juce::jmin (area.getWidth(), juce::GlyphArrangement::getStringWidthInt (brandFont, brand) + 4);
        g.setColour (Colours::text);
        g.setFont (brandFont);
        g.drawFittedText (brand, area.removeFromLeft (brandW), juce::Justification::centredLeft, 1, 0.7f);

        area.removeFromLeft (juce::roundToInt (14.0f * footerScale));
        g.setColour (Colours::textDim);
        g.setFont (Theme::font (h * 0.44f));
        g.drawFittedText (footerDetails (info), area, juce::Justification::centredRight, 1, 0.6f);
    }

    return out;
}

//==============================================================================
juce::String fileNameFor (juce::Time t)
{
    return juce::String (branding::pluginName) + " " + t.formatted ("%Y-%m-%d %H-%M-%S") + ".png";
}

juce::File uniqueFileFor (const juce::File& folder, juce::Time t)
{
    auto file = folder.getChildFile (fileNameFor (t));

    for (int n = 2; file.exists() && n < 1000; ++n)
        file = folder.getChildFile (fileNameFor (t).upToLastOccurrenceOf (".png", false, false) + " (" + juce::String (n) + ").png");

    return file;
}

juce::File defaultFolder()
{
    return juce::File::getSpecialLocation (juce::File::userPicturesDirectory).getChildFile (branding::pluginName);
}

juce::File folderFor (const juce::String& chosenFolder)
{
    if (chosenFolder.isNotEmpty() && juce::File::isAbsolutePath (chosenFolder))
        return juce::File (chosenFolder);

    return defaultFolder();
}

//==============================================================================
juce::MemoryBlock encodePng (const juce::Image& image)
{
    juce::MemoryOutputStream out;
    juce::PNGImageFormat png;

    if (! image.isValid() || ! png.writeImageToStream (image, out))
        return {};

    return out.getMemoryBlock();
}

juce::MemoryBlock makeClipboardDib (const juce::Image& source)
{
    if (! source.isValid())
        return {};

    const auto image = source.convertedToFormat (juce::Image::ARGB);
    const int w = image.getWidth(), h = image.getHeight();
    const size_t rowBytes = (size_t) w * 4;
    juce::MemoryBlock dib (40 + rowBytes * (size_t) h, true);
    auto* bytes = static_cast<juce::uint8*> (dib.getData());

    const auto put32 = [bytes] (size_t at, juce::uint32 v) { v = juce::ByteOrder::swapIfBigEndian (v); std::memcpy (bytes + at, &v, 4); };
    const auto put16 = [bytes] (size_t at, juce::uint16 v) { v = juce::ByteOrder::swapIfBigEndian (v); std::memcpy (bytes + at, &v, 2); };

    // BITMAPINFOHEADER (little-endian, like every Windows PC).
    put32 (0, 40);                                   // biSize
    put32 (4, (juce::uint32) w);                     // biWidth
    put32 (8, (juce::uint32) h);                     // biHeight (positive = rows from the bottom up)
    put16 (12, 1);                                   // biPlanes
    put16 (14, 32);                                  // biBitCount
    put32 (16, 0);                                   // biCompression = BI_RGB
    put32 (20, (juce::uint32) (rowBytes * (size_t) h));   // biSizeImage
    put32 (24, 2835);                                // 72 dpi
    put32 (28, 2835);

    const juce::Image::BitmapData bitmap (image, juce::Image::BitmapData::readOnly);

    for (int y = 0; y < h; ++y)
    {
        auto* dest = bytes + 40 + (size_t) (h - 1 - y) * rowBytes;
        const auto* src = bitmap.getLinePointer (y);

        for (int x = 0; x < w; ++x, dest += 4, src += bitmap.pixelStride)
        {
            auto p = *reinterpret_cast<const juce::PixelARGB*> (src);
            p.unpremultiply();   // screenshots are opaque, so this changes nothing in practice
            dest[0] = p.getBlue();
            dest[1] = p.getGreen();
            dest[2] = p.getRed();
            dest[3] = 255;
        }
    }

    return dib;
}

SaveResult save (const juce::Image& image, const juce::File& folder, juce::Time t)
{
    SaveResult r;
    r.width = image.getWidth();
    r.height = image.getHeight();
    r.png = encodePng (image);
    r.dib = makeClipboardDib (image);

    if (r.png.isEmpty())
    {
        r.error = "the picture could not be made";
        return r;
    }

    if (! folder.isDirectory())
        if (const auto made = folder.createDirectory(); made.failed())
        {
            r.error = "can't create the folder " + folder.getFullPathName();
            return r;
        }

    r.file = uniqueFileFor (folder, t);

    if (! r.file.replaceWithData (r.png.getData(), r.png.getSize()))
    {
        r.error = "can't write to " + folder.getFullPathName();
        r.file = juce::File();
        return r;
    }

    r.saved = true;
    return r;
}
}
