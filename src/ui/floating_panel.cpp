#include "ui/components.h"

namespace plumora::ui {

[[huxerui::composable]]
View SearchPanel(Workspace w) {
  auto query = UseState(TextEditingValue{});
  auto replacement = UseState(TextEditingValue{});
  auto field = UseViewHandle();
  const bool expanded = w.panel.Get() == Panel::Replace;
  Lifecycle([field] { field.RequestFocus(); }, w.panel_request.Get());
  // CodeEditor invalidates its matches on every edit, including replace and undo.
  Lifecycle([w, query] {
    if (!query->composition && !query->text.empty())
      w.Active()->editor.Search({.pattern = query->text});
  }, w.Active()->revision.Get());
  const auto navigate = [w, query](bool previous) {
    if (query->composition) return;
    auto tab = w.Active();
    if (query->text.empty() || !(previous ? tab->editor.FindPreviousSearchMatch()
                                         : tab->editor.FindNextSearchMatch()))
      w.toast.Show(msg::no_matches);
  };
  const auto replace = [w, query, replacement](bool all) {
    if (query->text.empty() || query->composition || replacement->composition) return;
    auto tab = w.Active();
    const auto result = tab->editor.GetSearchState();
    if (!result || !result->match_count || result->pattern != query->text) {
      w.toast.Show(msg::no_matches);
      return;
    }
    if (!all) {
      if (!tab->editor.ReplaceCurrentSearchMatch(replacement->text)) w.toast.Show(msg::no_matches);
    } else if (tab->editor.ReplaceAllSearchMatches(replacement->text)) {
      w.toast.Show(result->match_count == 1 ? w.tr(msg::replaced_one) :
                   w.tr(msg::replaced_many, result->match_count));
    }
  };
  const auto center = CrossAlign(CrossAxisAlignment::Center);
  const auto toggle = [w, expanded, field] {
    w.panel = expanded ? Panel::Find : Panel::Replace;
    field.RequestFocus();
  };
  auto input = TextField(query).Placeholder(msg::find)
      .InputConfiguration({.action = TextInputAction::Search, .autocorrect = false})
      .OnChanged([w, query](const TextEditingValue& value) {
        const bool changed = query->text != value.text || query->composition.has_value();
        query = value;
        if (!changed || value.composition) return;
        if (value.text.empty()) w.Active()->editor.ClearSearch();
        else w.Active()->editor.Search({.pattern = value.text});
      }).OnSubmitted([navigate] { navigate(false); }).With(field, Grow());
  std::vector<View> rows;
  rows.push_back(Row {
    Tool(expanded ? ink::icons::down : ink::icons::right,
         msg::toggle_replace, toggle),
    std::move(input),
    Tool(ink::icons::up, msg::previous, [navigate] { navigate(true); }).With(PreventFocusChange{}),
    Tool(ink::icons::down, msg::find_next, [navigate] { navigate(false); }).With(PreventFocusChange{}),
    Tool(ink::icons::close, msg::close, [w] { w.DismissPanel(); }),
  }.With(center));
  if (expanded) {
    rows.push_back(Row {
      Tool(plumora_ui::images::panel_flip, msg::flip_panel, [w] { w.panel_bottom = !w.panel_bottom; }),
      TextField(replacement).Placeholder(msg::replace_with)
          .OnChanged([replacement](const TextEditingValue& value) { replacement = value; })
          .OnSubmitted([replace] { replace(false); }).With(Grow()),
      Tool(plumora_ui::images::replace_one, msg::replace_one, [replace] { replace(false); }).With(PreventFocusChange{}),
      Tool(plumora_ui::images::replace_every, msg::replace_all, [replace] { replace(true); }).With(PreventFocusChange{}),
      Row{}.With(Frame{.width = 40.0F}),
    }.With(center));
  }
  return Column(std::move(rows)).With(Spacing(6), CrossAlign(CrossAxisAlignment::Stretch));
}

[[huxerui::composable]]
View LinePanel(Workspace w) {
  auto input = UseState(TextEditingValue{});
  auto field = UseViewHandle();
  Lifecycle([field] { field.RequestFocus(); }, w.panel_request.Get());
  const auto jump = [w, input, field] {
    if (input->composition) return;
    auto tab = w.Active();
    const auto count = tab->document.GetLineCount();
    const auto line = plumora::LineIndex(input->text, count);
    if (!line) {
      field.RequestFocus();
      w.toast.Show(w.tr(msg::line_error, count));
      return;
    }
    tab->editor.GotoPosition({*line, 0});
    w.DismissPanel();
  };
  return Row {
    TextField(input).Placeholder(w.tr(msg::line_hint, w.Active()->document.GetLineCount()))
        .InputConfiguration({.type = TextInputType::Number, .action = TextInputAction::Go})
        .OnChanged([input](const TextEditingValue& value) { input = value; })
        .OnSubmitted(jump).With(field, Grow()),
    Button(msg::jump).OnClick(jump),
    Tool(ink::icons::close, msg::close, [w] { w.DismissPanel(); }),
  }.With(Spacing(6), CrossAlign(CrossAxisAlignment::Center));
}

[[huxerui::composable]]
View FloatingPanel(Workspace w) {
  const auto& c = UseTheme().colors;
  const bool jump = w.panel.Get() == Panel::Line;
  auto edge = c.outline;
  edge.alpha *= 0.40F;
  auto shade = Color::Black();
  shade.alpha = 0.22F;
  const auto width = UseWindow().ClientSize().width;
  const auto margin = width < 500 ? 6.0F : 14.0F;
  auto card = Column {
    jump ? LinePanel(w) : SearchPanel(w),
  }.With(CrossAlign(CrossAxisAlignment::Stretch), Padding(8), Background(c.surface_container),
      CornerRadius(10), Border(edge), Shadow{shade, {0, 4}, 14});
  const auto available = std::max(0.0F, width - 2 * margin);
  return Stack{std::move(card).With(Frame{.width = std::min(jump ? 380.0F : 460.0F, available)})}
      .With(Align(HorizontalAlignment::End, w.panel_bottom ? VerticalAlignment::End : VerticalAlignment::Start),
            Padding(margin));
}

} // namespace plumora::ui
