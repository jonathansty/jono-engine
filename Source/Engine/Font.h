#pragma once

struct IDWriteTextFormat;

class Font
{
public:
    //! Provide a String containing a type name,
    //! and a number representing the desired size of the font
    //! Example m_MyFont = new Font(String("Consolas"), 96);
    Font(string const& font_name, float size);

    // Not intended to be used by students
    explicit Font(IDWriteTextFormat* text_format);

    virtual ~Font();

    // C++11 make the class non-copyable
    Font(Font const&) = delete;
    Font& operator=(Font const&) = delete;

    //-------------------------------------------------
    // Methods
    //-------------------------------------------------
    // Not intended to be used by students
    IDWriteTextFormat* get_text_format() const;

    //! Horizontal left align
    void set_align_h_left();

    //! Horizontal center align
    void set_align_h_center();

    //! Horizontal right align
    void set_align_h_right();

    //! Vertical top align
    void set_align_v_top();

    //! Vertical center align
    void set_align_v_center();

    //! Vertical bottom allign
    void set_align_v_bottom();

private:
    //!---------------------------
    //! Private methods
    //!---------------------------
    // Not intended to be used by students
    void load_text_format(wchar_t const* font_name, float size);

    //-------------------------------------------------
    // Datamembers
    //-------------------------------------------------
    IDWriteTextFormat* m_text_format = nullptr;
};