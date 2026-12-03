/*****************************************************************************/
/* Part of LibSass, released under the MIT license (See LICENSE.txt).        */
/*****************************************************************************/
#ifndef SASS_INSPECT_HPP
#define SASS_INSPECT_HPP

// sass.hpp must go before all system headers
// to get the __EXTENSIONS__ fix on Solaris.
#include "capi_sass.hpp"

#include "emitter.hpp"
#include "color_maps.hpp"
#include "visitor_css.hpp"
#include "visitor_value.hpp"
#include "visitor_selector.hpp"

namespace Sass {

  // public SelectorVisitor<void>

  // Inspect does roughly the same as serialize.dart
  class Inspect :
    public SelectorVisitor<void>,
    public ValueVisitor<void>,
    public CssVisitor<void>,
    public Emitter {

  public:

    virtual ~Inspect() {}

    bool isCompressed() {
      return output_style() == SASS_STYLE_COMPRESSED;
    }

    void write_number(double nr);

    void _writeHexComponent(int color);

    static sass::string PrintNumber(double nr, const OutputOptions& outopt);
    static sass::string PrintChannel(tl::optional<double> nr, const OutputOptions& outopt);

    // Whether quoted strings should be emitted with quotes.
    bool quotes;

    // So far this only influences how list are rendered.
    // If the separator is known to be comma, we append
    // a trailing comma for lists with a single item.
    bool inspect;

    // Set while emitting the selector argument of a pseudo
    // selector (e.g. `:not(.a)`), which must not get the
    // leading indentation of the outer selector list again.
    bool in_pseudo_selector;

    // The node a comment is compared with to decide if it is a
    // trailing comment (see `isTrailingComment`). This is the
    // previous visible sibling or, for the first child, the parent.
    // It's null at the root level before the first visible child.
    CssNode* trailingPrev;

    // We should probably pass an emitter, so we can switch implementation?
    Inspect(const OutputOptions& opt);
    Inspect(OutputOptions&&) = delete;
    Inspect(const OutputOptions&&) = delete;
    // Inspect(Logger& logger, const OutputOptions& opt);
    // The inherited emitter owns a noncopyable output buffer.
    Inspect(const Inspect&) = delete;
    Inspect& operator=(const Inspect&) = delete;

    void visitBlockStatements(CssNode* parent, const CssNodeVector& children);

    // Visit `children` of `parent` (null for the root) and keep track of
    // `trailingPrev`. Returns true if the only visible child was a comment
    // trailing the parent, so the block can be closed on the same line.
    bool acceptCssChildren(CssNode* parent, const CssNodeVector& children,
      bool specialLinefeeds = false);

    // Whether `node` is a comment that should be written on the same line
    // as `previous` (a sibling or the parent, as in dart-sass). Like
    // dart-sass, this compares the positions in the source files.
    bool isTrailingComment(CssNode* node, CssNode* previous);
    
    void renderQuotedString(sass::string_view text, uint8_t quotes = 0);
    void renderUnquotedString(sass::string_view text);

    /////////////////////////////////////////////////////////////////////////
    // Implement Selector Visitors
    /////////////////////////////////////////////////////////////////////////

    void visitCssParentSelector(CssParentSelector* parent) override;
    void visitAttributeSelector(AttributeSelector* sel) override;
    void visitClassSelector(ClassSelector* sel) override;
    void visitComplexSelector(ComplexSelector* sel) override;
    void visitCompoundSelector(CompoundSelector* sel) override;
    void visitIDSelector(IDSelector* sel) override;
    void visitPlaceholderSelector(PlaceholderSelector* sel) override;
    void visitPseudoSelector(PseudoSelector* sel) override;
    // void visitSelectorCombinator(SelectorCombinator* sel) override; // LibSass only
    void visitSelectorList(SelectorList* sel) override;
    void visitTypeSelector(TypeSelector* sel) override;

    virtual void visitSelectorComponent(CplxSelComponent* sel); // LibSass only
    virtual void visitSelectorCombinator(SelectorCombinator* sel); // LibSass only
    void writeSelectorCombinators(const SelectorCombinatorVector& combinators);

    /////////////////////////////////////////////////////////////////////////
    // Implement Value Visitors
    /////////////////////////////////////////////////////////////////////////

    bool _canUseHexForChannel(double channel);
    bool _canUseHexForColor(const Color* rgb);
    bool _tryIntegerRgb(const Color* rgb);

    virtual void _writeHsl(Color* color);
    virtual void _writeHwb(Color* color);
    virtual void _writeRgb(Color* color);
    sass::string _rgbChannels(const Color* rgb, const char* separator);
    virtual void _writeLegacyColor(Color* color);

    void _maybeWriteSlashAlpha(const Color* color);

    void _writeColorFunction(const Color* color);

    void visitBoolean(Boolean* value) override;
    void visitColor(Color* value) override;
    void visitFunction(Function* value) override;
    void visitCalculation(Calculation* value) override;
    void visitCalcOperation(CalcOperation* value) override;
    void visitMixin(Mixin* value) override;
    void visitModuleRef(ModuleRef* value) override;
    void visitList(List* value) override;
    void visitMap(Map* value) override;
    void visitNull(Null* value) override;
    void visitNumber(Number* value) override;
    void visitString(String* value) override;
    // Private helper for "messy" calc values
    void _writeCalculationValue(AstNode* node, bool wrap = true);
    void _writeCalculationUnits(Units* units);
    void _writeCalcUnits(const Number* nr, size_t skip);

    void write_channel(tl::optional<double> value, const char* unit);

    void visitNumber(double value, const char* unit);

    /////////////////////////////////////////////////////////////////////////
    // Implement CSS Visitors
    /////////////////////////////////////////////////////////////////////////

    void visitCssAtRule(CssAtRule* css) override;
    void visitCssComment(CssComment* css) override;
    void visitCssDeclaration(CssDeclaration* css) override;
    bool _IsInvisible(CssNode* node);
    void visitCssImport(CssImport* css) override;
    void visitCssKeyframeBlock(CssKeyframeBlock* css) override;
    void visitCssMediaRule(CssMediaRule* css) override;
    void visitCssRoot(CssRoot* css) override; // LibSass only
    void visitCssStyleRule(CssStyleRule* css) override;
    void visitCssSupportsRule(CssSupportsRule* css) override;

    /////////////////////////////////////////////////////////////////////////
    // Not part of visitors (used internally as entry points)
    /////////////////////////////////////////////////////////////////////////

    virtual void acceptCssString(const sass::string&);
    virtual void acceptCssMediaQuery(CssMediaQuery*);
    virtual void acceptInterpolation(Interpolation*);
    virtual void acceptNameSpaceSelector(SelectorNS*);

    /////////////////////////////////////////////////////////////////////////
    /////////////////////////////////////////////////////////////////////////

    void _writeMapElement(Interpolant* value);

    template<typename octet_iterator>
    bool _tryPrivateUseCharacter(const octet_iterator& it, const octet_iterator& end, size_t& offset);

  };

}
#endif
