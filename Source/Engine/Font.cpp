#include "engine.pch.h"

#include <dwrite.h>
#include "GameEngine.h"
#include "Font.h"

//---------------------------
// Font methods
//---------------------------
Font::Font(IDWriteTextFormat* text_format)
  : m_text_format(text_format)
{
}

Font::Font(string const& font_name, float size)
{
    std::wstring str(font_name.begin(), font_name.end());
    load_text_format(str.c_str(), size);
}

Font::~Font(void)
{
    if (m_text_format)
    {
        m_text_format->Release();
    }
}

void Font::load_text_format(wchar_t const* font_name, float size)
{
    IDWriteFactory* factory = GameEngine::instance()->get_dwrite_factory();
    if (!factory)
    {
        return;
    }

    HRESULT hr;
    // Create a DirectWrite text format object.
    hr = factory->CreateTextFormat(font_name, NULL, DWRITE_FONT_WEIGHT_NORMAL, DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, size, L"", &m_text_format);

    if (SUCCEEDED(hr))
    {
        // align left and top the text horizontally and vertically.
        m_text_format->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_LEADING);
        m_text_format->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_NEAR);
    }
    else
    {
        MessageBoxW(NULL, font_name, L"FONT BUILDING ERROR", MB_ICONERROR);
        exit(-1);
    }
}

IDWriteTextFormat* Font::get_text_format() const
{
    return m_text_format;
}

void Font::set_align_h_left()
{
    if (m_text_format)
    {
        m_text_format->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_LEADING);
    }
}

void Font::set_align_h_center()
{
    if (m_text_format)
    {
        m_text_format->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER);
    }
}

void Font::set_align_h_right()
{
    if (m_text_format)
    {
        m_text_format->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_TRAILING);
    }
}

void Font::set_align_v_top()
{
    if (m_text_format)
    {
        m_text_format->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_NEAR);
    }
}

void Font::set_align_v_center()
{
    if (m_text_format)
    {
        m_text_format->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    }
}

void Font::set_align_v_bottom()
{
    if (m_text_format)
    {
        m_text_format->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_FAR);
    }
}
