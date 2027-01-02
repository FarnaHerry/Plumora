#include "ui/components.h"
#include "markdown_view.h"

namespace plumora::ui {

namespace md = plumora::markdown;

[[huxerui::composable]]
View EditorPage(Book::Ptr tab, bool selected, bool searching, bool wrap, bool wysiwyg,
                float font_size, std::string family) {
  const auto& theme = UseTheme();
  const auto& c = theme.colors;
  auto focus = UseViewHandle();
  // The document survives host recreation. A controller can bind to only one mounted view.
  auto controller = ce::UseCodeEditor();
  Lifecycle([tab, controller, focus] {
    tab->editor = controller;
    tab->focus = focus;
    const auto range = std::exchange(tab->saved_range, {});
    if (range && !range->isCollapsed()) controller.SetSelection(*range);
    else {
      if (tab->caret.Get() != ce::TextPosition{}) controller.GotoPosition(tab->caret.Get());
      tab->selection = 0;
    }
    if (auto scroll = std::exchange(tab->saved_scroll, {}))
      controller.SetScroll(scroll->scroll_x, scroll->scroll_y);
    tab->can_undo = controller.CanUndo();
    tab->can_redo = controller.CanRedo();
    return [tab, controller] {
      // Another window may already have mounted this document.
      if (tab->editor == controller) tab->focus.reset();
    };
  });
  const Strings tr{UseService<Resources>(), UseEnvironment<Locale>()};
  Lifecycle([tab, tr] {
    tab->editor.SetContextMenuItemProvider([tr](const ce::ContextMenuRequest& request) {
      std::vector<ce::ContextMenuSection> sections;
      if (!request.link_target.empty())
        sections.push_back({{{"open_link", tr(msg::open_link)}, {"copy_link", tr(msg::copy_link)}}});
      if (request.has_selection)
        sections.push_back({{{"cut", tr(msg::cut)}, {"copy", tr(msg::copy)}}});
      sections.push_back({{{"paste", tr(msg::paste)}, {"select_all", tr(msg::select_all)}}});
      return sections;
    });
    tab->editor.SetSelectionMenuItemProvider([tr](const ce::TextRange&) {
      return std::vector<ce::SelectionMenuItem>{
          {"cut", tr(msg::cut)}, {"copy", tr(msg::copy)},
          {"paste", tr(msg::paste)}, {"select_all", tr(msg::select_all)}};
    });
  }, tr.locale, selected);
  Lifecycle([focus, selected, searching] {
    if (selected && !searching) focus.RequestFocus();
  }, selected, searching);
  ce::EditorOptions options;
  options.focus_handle = focus;
  options.document = tab->document;
  options.undo_history = tab->undo_history;
  options.normalize_line_endings = [weak = std::weak_ptr<Tab>(tab)](std::string& text) {
    if (auto page = weak.lock()) NormalizeEndings(text, page->Ending());
  };
  auto& settings = options.settings;
  settings.editor_text_size = font_size;
  settings.scale = tab->scale.Get();
  settings.font_family = EditorFont(family);
  settings.wrap_mode = wrap ? ce::WrapMode::WORD_BREAK : ce::WrapMode::NONE;
  settings.gutter_visible = false;
  settings.show_split_line = false;
  settings.auto_indent_mode = ce::AutoIndentMode::NONE;
  settings.backspace_unindent = false;
  settings.insert_spaces = false;
  settings.line_spacing_mult = 1.55F;
  settings.current_line_render_mode = ce::CurrentLineRenderMode::NONE;
  options.theme = ce::EditorTheme::FromThemeSpec(theme);
  options.theme->background_color = c.background;
  // This CodeEditor revision still paints the gutter numbers when its width is zero.
  options.theme->line_number_color = Color::Transparent();
  options.theme->current_line_number_color = Color::Transparent();
  options.theme->text_color = c.on_surface;
  options.theme->cursor_color = c.secondary;
  options.theme->search_current_border_color = c.secondary;
  const auto markdown = UseState(std::make_shared<md::LiveMarkdown>());
  if (wysiwyg) {
    md::RegisterStyles(*options.theme, c.on_surface, c.on_surface_variant, c.secondary, c.surface_container_high);
    options.decoration_providers.push_back(markdown.Get());
  }
  return ce::CodeEditor(controller, std::move(options))
      .On<ce::EditorEvents::TextChanged>([tab](const ce::TextChangedEvent& event) {
        tab->Changed(event);
      })
      .On<ce::EditorEvents::ScaleChanged>([tab](const ce::ScaleChangedEvent& event) {
        tab->scale = event.scale;
      })
      .On<ce::EditorEvents::SelectionChanged>([tab](const ce::SelectionChangedEvent& event) {
        if (!event.selection) {
          tab->selection = 0;
          return;
        }
        const auto range = event.selection->normalized();
        const auto breaks = range.end.line - range.start.line;
        const bool all = range.start == ce::TextPosition{} && range.end.line + 1 == tab->document.GetLineCount()
            && range.end.column == tab->document.GetLineColumns(range.end.line);
        tab->selection = breaks + (all ? tab->stats->characters :
            plumora::TextStats(tab->document.CreateSnapshot().GetRangeText(range)).characters);
      })
      .On<ce::EditorEvents::CursorChanged>([tab](const ce::CursorChangedEvent& event) {
        tab->caret = event.cursor_position;
      })
      .With(Padding(EdgeInsets{.top = 16}));
}

} // namespace plumora::ui
