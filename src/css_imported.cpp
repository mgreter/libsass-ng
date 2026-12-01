#include "css_imported.hpp"

#include "ast_css.hpp"
#include "eval.hpp"

namespace Sass {

  /////////////////////////////////////////////////////////////////////////
  /////////////////////////////////////////////////////////////////////////

  ImportedCssVisitor::ImportedCssVisitor(Eval& eval)
    : eval(eval)
  {}

  /////////////////////////////////////////////////////////////////////////
  /////////////////////////////////////////////////////////////////////////

  static bool SkipNone(CssNode* node) {
    return false;
  }

  static bool SkipStyleRules(CssNode* node) {
    return node->isaCssStyleRule() != nullptr;
  }

  static bool SkipStyleAndMediaRules(CssNode* node) {
    return SkipStyleRules(node) || node->isaCssMediaRule() != nullptr;
  }

  void Sass::ImportedCssVisitor::visitCssAtRule(CssAtRule* css)
  {
    if (css->empty()) {
      eval.current->addChildAt(css, false);
    }
    else {
      eval._addChild(css, SkipStyleRules);
    }
  }

  void ImportedCssVisitor::visitCssComment(CssComment* css)
  {
    if (eval.current == eval._stylesheet->compiled && eval.isStillInTopHeaders()) {
      eval._endOfImports += 1;
    }
    eval._addChild(css, SkipNone);
  }

  void ImportedCssVisitor::visitCssDeclaration(CssDeclaration* css)
  {
    eval._addChild(css, SkipNone);
    // std::cerr << "THIS SHOULD NOT HAPPEN, NO CSS DECLARATION BLOCKS!!!!\n";
  }

  void ImportedCssVisitor::visitCssImport(CssImport* css)
  {
    if (eval.current != eval._stylesheet->compiled) {
      eval._addChild(css, SkipNone);
    }
    else if (eval._endOfImports == eval._stylesheet->compiled->size()) {
      eval._addChild(css, SkipNone);
      eval._endOfImports += 1;
    }
    else {
      eval._outOfOrderImports.push_back(css);
    }
  }

  void ImportedCssVisitor::visitCssKeyframeBlock(CssKeyframeBlock* css)
  {
    // Only visits top-level nodes of a module's CSS, and keyframe blocks
    // only exist inside `@keyframes` at-rules (dart-sass asserts as well).
    SASS_ASSERT(false, "visitCssKeyframeBlock() should never be called");
  }

  void ImportedCssVisitor::visitCssMediaRule(CssMediaRule* css)
  {
    if (!eval.mediaQueries || eval.mediaQueries->empty()) {
      eval._addChild(css, SkipStyleAndMediaRules);
    }
    else {
      bool bubbleQuery = true;
      CssMediaQueryVector result; // not required, remove
      CssMediaQueryVectorObj merged = eval.mergeMediaQueries(eval.mediaQueries, css->queries(), result, bubbleQuery);
      if (merged == nullptr || merged->empty()) { eval._addChild(css, SkipStyleRules); }
      else { eval._addChild(css, SkipStyleAndMediaRules); }
    }
  }

  void ImportedCssVisitor::visitCssRoot(CssRoot* css)
  {
    for (auto& child : css->elements()) {
      child->accept(this);
    }
  }

  void ImportedCssVisitor::visitCssStyleRule(CssStyleRule* css)
  {
    // Plain CSS rules with an explicit `&` inside a style rule are
    // not nested by the evaluator, so they stay in the current rule.
    if (css->fromPlainCss22() && eval._styleRule() &&
      Eval::containsParentSelector(css->selector())) {
      eval._addChild(css, SkipNone);
    }
    else {
      eval._addChild(css, SkipStyleRules);
    }
  }

  void ImportedCssVisitor::visitCssSupportsRule(CssSupportsRule* css)
  {
    eval._addChild(css, SkipStyleRules);
  }

  /////////////////////////////////////////////////////////////////////////
  /////////////////////////////////////////////////////////////////////////

}

