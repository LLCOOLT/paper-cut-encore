// nn::font::TagProcessorBase and ExtendedTagProcessorBase: what the writer does with the control codes of a text. The
// game's own processor (msg::TagProcessor) handles its tags and the line feed and leaves the rest to these.

#include <utility>

#include "types.h"

#include "nn/font/font_TagProcessorBase.h"

namespace nn {
namespace font {
namespace {

/** The tab and fixed widths have no functions to read them; a derived class may name them. */
template <typename CharType>
struct WriterFields : TextWriterBase<CharType> {
    static int GetTabWidth(const TextWriterBase<CharType>& writer) { return writer.*(&WriterFields::m_TabWidth); }
    static bool IsWidthFixed(const TextWriterBase<CharType>& writer) { return writer.*(&WriterFields::m_IsWidthFixed); }
    static float GetFixedWidth(const TextWriterBase<CharType>& writer) { return writer.*(&WriterFields::m_FixedWidth); }
};

template <typename CharType>
void FeedLine(PrintContext<CharType>* context) {
    TextWriterBase<CharType>& writer = *context->writer;
    writer.SetCursor(context->xOrigin, writer.GetCursorY() + writer.GetLineHeight());
}

/** Moves the cursor to the next tab stop of the line. */
template <typename CharType>
void Tab(PrintContext<CharType>* context) {
    typedef WriterFields<CharType> Fields;
    TextWriterBase<CharType>& writer = *context->writer;
    float charWidth = Fields::GetFixedWidth(writer);
    if (!Fields::IsWidthFixed(writer)) {
        charWidth = writer.GetFont() != nullptr ? static_cast<float>(writer.GetFont()->GetWidth()) * writer.GetScaleX() : 0.0f;
    }
    float width = static_cast<float>(Fields::GetTabWidth(writer)) * charWidth;
    if (width > 0.0f) {
        int stop = static_cast<int>((writer.GetCursorX() - context->xOrigin) / width) + 1;
        writer.SetCursorX(context->xOrigin + static_cast<float>(stop) * width);
    }
}

void Normalize(Rectangle* rect) {
    if (rect->right < rect->left) {
        std::swap(rect->left, rect->right);
    }
    if (rect->bottom < rect->top) {
        std::swap(rect->top, rect->bottom);
    }
}

/** Leaves the writer as it was: the space before the next character is not touched. */
const int OPERATION_NONE = 0;

}  // namespace

template <typename CharType>
TagProcessorBase<CharType>::TagProcessorBase() {}
template <typename CharType>
TagProcessorBase<CharType>::~TagProcessorBase() {}

template <typename CharType>
typename TagProcessorBase<CharType>::Operation TagProcessorBase<CharType>::Process(uint32_t code,
                                                                                   PrintContext<CharType>* context) {
    if (code == '\n') {
        FeedLine(context);
        return Operation_NextLine;
    }
    if (code == '\t') {
        Tab(context);
        return Operation_NoCharSpace;
    }
    return static_cast<Operation>(OPERATION_NONE);
}

template <typename CharType>
typename TagProcessorBase<CharType>::Operation TagProcessorBase<CharType>::CalculateRect(
    Rectangle* rect, PrintContext<CharType>* context, uint32_t code) {
    TextWriterBase<CharType>& writer = *context->writer;
    if (code == '\n') {
        // From the end of the line to the start of the next one, with that line's height.
        rect->right = writer.GetCursorX();
        rect->top = writer.GetCursorY();
        FeedLine(context);
        rect->left = writer.GetCursorX();
        rect->bottom = writer.GetCursorY() + writer.GetFontHeight();
        Normalize(rect);
        return Operation_NextLine;
    }
    if (code == '\t') {
        rect->left = writer.GetCursorX();
        Tab(context);
        rect->right = writer.GetCursorX();
        rect->top = writer.GetCursorY();
        rect->bottom = rect->top + writer.GetFontHeight();
        Normalize(rect);
        return Operation_NoCharSpace;
    }
    return static_cast<Operation>(OPERATION_NONE);
}

template <typename CharType>
float TagProcessorBase<CharType>::AcquireLineHeight(const TextWriterBase<CharType>* writer) const {
    return writer->GetLineHeight();
}

// For processors that keep something for the length of a text.
template <typename CharType>
void TagProcessorBase<CharType>::BeginPrint(PrintContext<CharType>*) {}
template <typename CharType>
void TagProcessorBase<CharType>::EndPrint(PrintContext<CharType>*) {}
template <typename CharType>
void TagProcessorBase<CharType>::BeginCalculateRect(PrintContext<CharType>*) {}
template <typename CharType>
void TagProcessorBase<CharType>::EndCalculateRect(PrintContext<CharType>*) {}
template <typename CharType>
void TagProcessorBase<CharType>::BeginPrint(const TextWriterBase<CharType>*, const CharType*, const CharType*) {}
template <typename CharType>
void TagProcessorBase<CharType>::EndPrint(const TextWriterBase<CharType>*, const CharType*, const CharType*) {}
template <typename CharType>
void TagProcessorBase<CharType>::BeginCalculateRect(const TextWriterBase<CharType>*, const CharType*,
                                                    const CharType*) {}
template <typename CharType>
void TagProcessorBase<CharType>::EndCalculateRect(const TextWriterBase<CharType>*, const CharType*, const CharType*) {}

/**
 * Skips the tag; none of the SDK's own tags are carried out, since the game never prints with this processor. A tag is
 * 0x0e, group, type, the size of its data in bytes and the data; its end is 0x0f, group, type.
 */
template <typename CharType>
typename ExtendedTagProcessorBase<CharType>::Operation ExtendedTagProcessorBase<CharType>::ProcessImpl(
    uint32_t code, PrintContext<CharType>* context, Rectangle* rect) {
    const uint32_t tagStart = 0x0e;
    const uint32_t tagEnd = 0x0f;
    if (code != tagStart && code != tagEnd) {
        return rect != nullptr ? TagProcessorBase<CharType>::CalculateRect(rect, context, code)
                               : TagProcessorBase<CharType>::Process(code, context);
    }
    ptrdiff_t left = context->strEnd - context->str;
    ptrdiff_t length = code == tagEnd ? 2 : 3;
    if (code == tagStart && left >= length) {
        length += static_cast<ptrdiff_t>(context->str[2]) / static_cast<ptrdiff_t>(sizeof(CharType));
    }
    context->str += length < left ? length : left;
    return static_cast<Operation>(OPERATION_NONE);
}

template class TagProcessorBase<char>;
template class TagProcessorBase<uint16_t>;
template class ExtendedTagProcessorBase<char>;
template class ExtendedTagProcessorBase<uint16_t>;

}  // namespace font
}  // namespace nn
