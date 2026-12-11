#pragma once

#include "gfx/rhi.h"

class TextureHandle;

class ENGINE_API Bitmap
{
public:
    Bitmap();
    virtual ~Bitmap();

    static unique_ptr<Bitmap> load(string const& filename);

    // C++11 make the class non-copyable
    Bitmap(Bitmap const&) = delete;
    Bitmap& operator=(Bitmap const&) = delete;

    //-------------------------------------------------
    // Methods
    //-------------------------------------------------
    gfx::ImageHandle const& get_image() const;

    //! Returns the width of this image
    int get_width() const;

    //! Returns the height of this image
    int get_height() const;

    //! Returns the opacity of this image
    double get_opacity() const;

    //! The opacity level of an image has a range from 0 to 1
    //! The GameEngine uses the opacity level to blend the image with the background
    void set_opacity(double opacity);

    //! Scans all pixels and turns the pixels with the given color transparent.
    //! Be carefull!! this is a very expensive operation. Use it in the GameStart only.
    //! alpha is ignored
    void set_transparency_color(u32 transparent_color);

    //! Gets the filename of the bitmap.
    string get_file_name();

private:
#if 0 
	static HRESULT LoadBitmapFromFile(ID2D1RenderTarget* renderTargetPtr, IWICImagingFactory* wICFactoryPtr, const string& uriRef, UINT destinationWidth, UINT destinationHeight, IWICFormatConverter** formatConvertorPtrPtr);
#endif

    //-------------------------------------------------
    // Datamembers
    //-------------------------------------------------
    std::shared_ptr<TextureHandle> m_resource;

    double m_opacity = 1.0; // range: between 0 and 1
    string m_file_name;
};
