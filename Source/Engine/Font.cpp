#include "engine.pch.h"

#include <dwrite.h>
#include "GameEngine.h"
#include "Font.h"

//---------------------------
// Font methods
//---------------------------
Font::Font(IDWriteTextFormat* text_format_ptr)
  : m_text_format_ptr(text_format_ptr)
{
}

Font::Font(string const& font_name, float size)
{
    std::wstring str(font_name.begin(), font_name.end());
    LoadTextFormat(str.c_str(), size);
}

Font::~Font(void)
{
    m_text_format_ptr->Release();
}

void Font::LoadTextFormat(wchar_t const* font_name, float size)
{
    HRESULT hr;
    // Create a DirectWrite text format object.
    hr = GameEngine::instance()->get_dwrite_factory()->CreateTextFormat(font_name, NULL, DWRITE_FONT_WEIGHT_NORMAL, DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, size, L"", &m_text_format_ptr);

    if (SUCCEEDED(hr))
    {
        // align left and top the text horizontally and vertically.
        m_text_format_ptr->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_LEADING);
        m_text_format_ptr->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_NEAR);
    }
    else
    {
        MessageBoxW(NULL, font_name, L"FONT BUILDING ERROR", MB_ICONERROR);
        exit(-1);
    }
}

IDWriteTextFormat* Font::GetTextFormat() const
{
    return m_text_format_ptr;
}

void Font::SetAlignHLeft()
{
    m_text_format_ptr->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_LEADING);
}

void Font::SetAlignHCenter()
{
    m_text_format_ptr->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER);
}

void Font::SetAlignHRight()
{
    m_text_format_ptr->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_TRAILING);
}

void Font::SetAlignVTop()
{
    m_text_format_ptr->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_NEAR);
}

void Font::SetAlignVCenter()
{
    m_text_format_ptr->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
}

void Font::SetAlignVBottom()
{
    m_text_format_ptr->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_FAR);
}
