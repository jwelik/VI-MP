#include "pause_sheet.h"

#include <algorithm>
#include <mutex>

namespace pause_sheet {
namespace {
namespace rbf = modsdk::rbf;
using rbf::element;
using rbf::make;
using rbf::make_typed;
using rbf::Node;
using rbf::value_bool;
using rbf::value_double;
using rbf::value_int;

struct Owned {
    const void* owner;
    std::string id;
    Sheet sheet;
};
std::mutex g_lock;
std::vector<Owned> g_sheets;

size_t letters(std::string_view s) {
    return static_cast<size_t>(std::count_if(s.begin(), s.end(), [](char c) { return (c & 0xC0) != 0x80; }));
}

struct Box {
    const char* h = "STRETCH";
    const char* v = "STRETCH";
    double width = 0, height = 0, left = 0, top = 0, right = 0;
};
Node params(const Box& b) {
    std::vector<Node> c;
    if (b.left != 0) c.push_back(value_double("leftMargin", b.left));
    if (b.top != 0) c.push_back(value_double("topMargin", b.top));
    if (b.right != 0) c.push_back(value_double("rightMargin", b.right));
    if (b.width > 0) c.push_back(value_double("width", b.width));
    if (b.height > 0) c.push_back(value_double("height", b.height));
    c.push_back(element("widthContentMode", b.width > 0 ? "CONTENT_MODE_RAW" : "CONTENT_MODE_AUTO"));
    c.push_back(element("heightContentMode", b.height > 0 ? "CONTENT_MODE_RAW" : "CONTENT_MODE_AUTO"));
    c.push_back(element("horizontalAlignment", std::string("HALIGN_") + b.h));
    c.push_back(element("verticalAlignment", std::string("VALIGN_") + b.v));
    return make("LayoutParams", std::move(c));
}
Node stretch() { return make_typed("SpecializedLayoutParams", "rage__fwuiStretchParams", {element("Stretch", "FILL")}); }
Node cell(int row, int column) {
    std::vector<Node> c;
    if (row) c.push_back(value_int("row", row));
    if (column) c.push_back(value_int("column", column));
    return make_typed("DependencyLayoutParams", "rage__GridChildParams", std::move(c));
}
// size 0: what is left; below 0: as wide as its content.
Node track(double size) {
    if (size == 0) return make("Item", {});
    if (size < 0) return make("Item", {element("type", "SIZING_TYPE_AUTO")});
    return make("Item", {value_double("size", size), element("type", "SIZING_TYPE_PIXEL")});
}
Node grid_of(const std::vector<double>& columns, const std::vector<double>& rows) {
    std::vector<Node> c, r, both;
    for (double s : columns) c.push_back(track(s));
    for (double s : rows) r.push_back(track(s));
    both.push_back(make("columns", std::move(c)));
    both.push_back(make("rows", std::move(r)));
    return make_typed("SpecializedLayoutParams", "rage__GridParams", std::move(both));
}
Node text(const std::string& name, const std::string& words, const char* style, const Box& box, Node place) {
    return make_typed("Item", "UIText", {params(box), std::move(place), element("Style", style), element("Name", name),
                                         element("RawText", words)});
}
Node solid(const char* color) {
    return make("FillProperties",
                {make_typed("FillParameters", "rage__fwuiSolidColorParameters", {element("Color", color)})});
}

// A key as the game draws one: a light cap with dark letters.
Node cap(const std::string& words) {
    const double wide = (std::max)(64.0, 28.0 + 26.0 * static_cast<double>(letters(words)));
    Node edge = make_typed("Item", "UIRectangle", {params({}), stretch(), element("Name", "RECT_Edge"), solid("COLOR_STROKE_DARK")});
    Box in;
    in.left = in.right = in.top = 4, in.height = 56, in.v = "TOP";
    Node face = make_typed("Item", "UIRectangle", {params(in), stretch(), element("Name", "RECT_Face"), solid("COLOR_BACKGROUND_LIGHT")});
    Box mid;
    mid.h = "CENTER", mid.v = "CENTER";
    Node label = text("TXT_Cap", words, "MENU_TEXT_NEUTRAL_ENABLED", mid, cell(0, 0));
    label.children.push_back(element("Color", "COLOR_BACKGROUND_DARK"));
    Box box;
    box.width = wide, box.height = 64, box.h = "RIGHT", box.v = "CENTER";
    return make_typed("Item", "rage__fwuiPanel", {params(box), cell(0, 0), element("Name", "PAN_Cap"),
                                                  make("Children", {std::move(edge), std::move(face), std::move(label)})});
}

Node key_row(const Key& key, size_t n) {
    Box box, words;
    box.height = 104, box.v = "TOP";
    words.v = "CENTER";
    return make_typed(
        "Item", "rage__fwuiGrid",
        {params(box), grid_of({300, 28, 0}, {0}), element("Name", "GRD_Key_" + std::to_string(n)),
         make("Children", {cap(key.cap), text("TXT_Key", key.text, "SETTINGS_TEXT_CONTROLLER_BUTTON_ALIGN_LEFT", words, cell(0, 2))})});
}

Node column(const Group& g, size_t from, size_t to, int at) {
    std::vector<Node> rows;
    for (size_t i = from; i < to; ++i) rows.push_back(key_row(g.keys[i], i));
    Box box;
    box.v = "TOP";
    return make_typed("Item", "rage__fwuiStackPanel",
                      {params(box), make_typed("SpecializedLayoutParams", "rage__StackPanelParams", {}), cell(3, at),
                       element("Name", "SP_Keys_" + std::to_string(at)), make("Children", std::move(rows))});
}

Node span(Node node, int columns) {
    if (Node* place = node.child("DependencyLayoutParams")) place->children.push_back(value_int("columnSpan", columns));
    return node;
}

// What the right side shows while the list's entry n has the focus.
Node side(const std::string& screen, const std::string& page, const Group& g, size_t n) {
    std::vector<Node> inside;
    Box title;
    title.h = "CENTER", title.v = "TOP";
    inside.push_back(span(text("TXT_Title", g.title.empty() ? g.label : g.title, "MENU_SUBHEADER", title, cell(0, 0)), 2));
    if (!g.picture.empty()) {
        Box image;
        image.h = "CENTER", image.v = "TOP", image.width = g.width, image.height = g.height;
        inside.push_back(span(make_typed("Item", "UIImage",
                                         {params(image), stretch(), cell(1, 0), element("Name", "IMG_Picture"),
                                          element("TextureDictionary", g.picture), element("Texture", g.picture)}),
                              2));
    }
    // One column up to 6 keys without a picture, two above.
    const size_t half = (g.keys.size() + 1) / 2;
    inside.push_back(column(g, 0, half, 0));
    if (half < g.keys.size()) inside.push_back(column(g, half, g.keys.size(), 1));
    const std::string focus = screen + ".Children.PREFAB_Options_" + page +
                              ".Children.PAN_Navigation_Container.Children.VB_Navigation_Scaler.Children.GRD_Navigation_"
                              "Content.Children.PAN_Navigation_List_Host.Children.STACK_Navigation_" +
                              page + ".Children.PREFAB_List_Item_Vimp_" + std::to_string(n) +
                              ".BehaviorSet.Behaviors.focusable.Focused";
    Node binding = make("BindingSet",
                        {make("LinkRequests",
                              {make("Item", {make("MemberPath", {element("PathType", "PATH_LOCAL"), element("Path", "Visible")}),
                                             make("BindingSetup", {element("PathType", "PATH_LOCAL"), element("Path", focus)})})})});
    return make_typed("Item", "rage__fwuiGrid",
                      {params({}), std::move(binding),
                       grid_of({0, 0}, {110, g.picture.empty() ? 1.0 : g.height + 48.0, 16, 0}),
                       element("Name", "GRD_Side_" + std::to_string(n)), make("Children", std::move(inside))});
}

// The ring at the end of an entry, full while it has the focus.
Node ring() {
    Node binding = make(
        "Item", {make("MemberPath", {element("PathType", "PATH_LOCAL"), element("Path", "Style")}),
                 make("BindingSetup", {element("PathType", "PATH_LOCAL"),
                                       element("Path", "^.^.^.^.BehaviorSet.Behaviors.focusable.Focused")}),
                 make_typed("Converter", "rage__fwuiBoolHashValueConversion",
                            {element("OnTrue", "RADIO_BUTTON_ON"), element("OnFalse", "RADIO_BUTTON_OFF")})});
    Box box;
    box.h = "RIGHT", box.v = "CENTER", box.width = box.height = 44, box.right = 40;
    return make_typed("Item", "UICircle",
                      {params(box), make("BindingSet", {make("LinkRequests", {std::move(binding)})}), stretch(), cell(0, 2),
                       element("Style", "RADIO_BUTTON_OFF"), element("Name", "CIR_Button")});
}

bool fail(std::string* error, const char* why) {
    if (error) *error = why;
    return false;
}
void set_text_of(Node& node, const char* what, std::string_view value) {
    if (Node* c = node.child(what)) c->set_text(value);
    else node.children.push_back(element(what, value));
}
void set_visible(Node& node, bool on) {
    node.children.erase(std::remove_if(node.children.begin(), node.children.end(),
                                       [](const Node& c) { return c.kind == Node::Kind::Value && c.name == "Visible"; }),
                        node.children.end());
    node.children.push_back(value_bool("Visible", on));
}
}  // namespace

const char* set(const void* owner, std::string_view id, Sheet sheet) {
    const auto bad = [](const std::string& s) { return letters(s) > kMostText || s.find('\0') != std::string::npos; };
    if (id.empty() || id.size() > 64) return "invalid_id";
    if (sheet.title.empty() || bad(sheet.title) || bad(sheet.heading)) return "invalid_title";
    if (sheet.groups.empty() || sheet.groups.size() > kMostGroups) return "invalid_groups";
    for (const Group& g : sheet.groups) {
        if (g.label.empty() || bad(g.label) || bad(g.title)) return "invalid_groups";
        if (g.keys.size() > kMostKeys) return "too_many_keys";
        for (const Key& k : g.keys)
            if (k.cap.empty() || letters(k.cap) > 10 || bad(k.text)) return "invalid_key";
    }
    std::lock_guard<std::mutex> hold(g_lock);
    for (Owned& o : g_sheets)
        if (o.owner == owner && o.id == id) return o.sheet = std::move(sheet), nullptr;
    if (g_sheets.size() >= kMostSheets) return "too_many_pages";
    g_sheets.push_back({owner, std::string(id), std::move(sheet)});
    return nullptr;
}

void remove(const void* owner, std::string_view id) {
    std::lock_guard<std::mutex> hold(g_lock);
    g_sheets.erase(std::remove_if(g_sheets.begin(), g_sheets.end(),
                                  [&](const Owned& o) { return o.owner == owner && o.id == id; }),
                   g_sheets.end());
}

void release(const void* owner) {
    std::lock_guard<std::mutex> hold(g_lock);
    g_sheets.erase(std::remove_if(g_sheets.begin(), g_sheets.end(), [&](const Owned& o) { return o.owner == owner; }),
                   g_sheets.end());
}

std::vector<Sheet> all() {
    std::lock_guard<std::mutex> hold(g_lock);
    std::vector<Sheet> out;
    for (const Owned& o : g_sheets) out.push_back(o.sheet);
    return out;
}

bool finish(Node& page, const std::string& name, const Sheet& sheet, std::string* error) {
    Node* blade = rbf::find_named(page, "PRE_Blade_Background");
    Node* content = rbf::find_named(page, "GRD_Navigation_Content");
    Node* header = rbf::find_named(page, "TXT_Header");
    Node* children = page.child("Children");
    Node* place = content ? content->child("SpecializedLayoutParams") : nullptr;
    if (!blade || !header || !children || !place || !place->child("rows") || !content->child("Children"))
        return fail(error, "Game's subscreen is not built as expected (the sheet)");
    // Settings' own colours and picture over the whole screen, in place of the dark blade.
    set_visible(*blade, false);
    set_text_of(*header, "Style", "MENU_SUBHEADER");
    // Settings' places: the header on top, a heading over the list.
    *place->child("rows") = make("rows", {track(56), track(310), track(104), track(0), track(120), track(56)});
    if (!sheet.heading.empty()) {
        Box box;
        box.v = "TOP";
        content->child("Children")->children.push_back(text("TXT_Heading", sheet.heading, "MENU_SUBHEADER", box, cell(2, 1)));
    }
    for (size_t n = 0; n < sheet.groups.size(); ++n) {
        Node* entry = rbf::find_named(page, "PREFAB_List_Item_Vimp_" + std::to_string(n));
        Node* label = entry ? rbf::find_named(*entry, "TXT_Label") : nullptr;
        Node* row = label ? rbf::parent_of(*entry, label) : nullptr;
        if (!row) return fail(error, "a sheet's entry is not built as expected");
        if (Node* body = rbf::find_named(*entry, "backgroundBodyStyle"))
            if (Node* style = body->child("StyleConversion")) set_text_of(*style, "SourceID", "common_controls+list_item_background");
        row->children.push_back(ring());
    }
    std::vector<Node> sides;
    for (size_t n = 0; n < sheet.groups.size(); ++n) sides.push_back(side("@.SCRN_PauseMenu.Children." + name, name, sheet.groups[n], n));
    Box area, view;
    area.width = 2560, area.height = 1640, area.left = 30, area.top = 380, area.h = "LEFT", area.v = "TOP";
    view.width = 2660, view.height = 2160, view.h = "RIGHT", view.v = "TOP";
    Node panel = make_typed("Item", "rage__fwuiPanel", {params(area), element("Name", "PAN_Sides"), make("Children", std::move(sides))});
    Node right = make_typed("Item", "rage__fwuiViewbox",
                            {params(view),
                             make_typed("SpecializedLayoutParams", "rage__ViewboxParams", {element("stretchType", "STRETCH_TYPE_DYNAMIC")}),
                             element("Name", "VB_Sides"), make("Children", {std::move(panel)})});
    Node back = make_typed("Item", "UIRectangle", {params({}), stretch(), element("Style", "DUSTY_NEON_RIGHT_TOP_GRADIENT"),
                                                   element("Name", "RECT_Background_Gradient")});
    Node art = make_typed("Item", "UIImage", {stretch(), element("Style", "MENU_BACKGROUND_GENERAL_ART_9"),
                                              element("Name", "IMG_Background_Art")});
    children = page.child("Children");
    children->children.insert(children->children.begin(), std::move(art));
    children->children.insert(children->children.begin(), std::move(back));
    children->children.push_back(std::move(right));
    return true;
}
}  // namespace pause_sheet
