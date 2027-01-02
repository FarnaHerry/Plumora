#include "text_file.h"

#include "core_test_support.h"
#include "core/document.h"
#include <memory>

namespace ce = huxerui::codeeditor;

int main() {
  using E = plumora::LineEnding;
  ce::EditorCore editor{std::make_shared<codeeditor_test::FixedWidthMeasurer>(), ce::CoreOptions{}};
  editor.setViewport({640, 320});
  const std::string original = "羽🪶\r\n\r文\n";
  auto doc = std::make_shared<ce::CoreDocument>(original);
  editor.loadDocument(doc);
  const ce::TextRange selection{{2, 1}, {0, 3}};
  editor.setSelection(selection);
  editor.normalize_line_endings = [](std::string& text) { NormalizeEndings(text, E::CR); };
  auto result = editor.convertLineEndings(editor.normalize_line_endings);
  if (!result.handled || doc->getU8Text() != "羽🪶\r\r文\r" || editor.getSelection() != selection) return 1;
  editor.undo();
  if (doc->getU8Text() != original || editor.canUndo() || editor.getSelection() != selection) return 2;
  editor.redo();
  if (doc->getU8Text() != "羽🪶\r\r文\r" || editor.canRedo() || editor.getSelection() != selection) return 3;

  // A blank document has no neighboring separator to inherit.
  doc = std::make_shared<ce::CoreDocument>("");
  editor.loadDocument(doc);
  ce::CoreKeyEvent key;
  key.key_code = ce::KeyCode::ENTER;
  for (auto modifiers : {ce::KeyModifier::NONE, ce::KeyModifier::CTRL,
                         ce::KeyModifier::CTRL | ce::KeyModifier::SHIFT}) {
    key.modifiers = modifiers;
    if (!editor.handleKeyEvent(key).handled || doc->getU8Text() != "\r") return 4;
    editor.undo();
    if (!doc->getU8Text().empty()) return 5;
  }
  return 0;
}
