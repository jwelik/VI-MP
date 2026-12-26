#include "map_layout.h"

#include <algorithm>
#include <atomic>
#include <cstring>
#include <map>
#include <mutex>

#include "third_party/modsdk/rbf.h"

namespace map_layout {
namespace {
using modsdk::rbf::Document;
using modsdk::rbf::Node;
namespace rbf = modsdk::rbf;

bool contains(std::string_view all, std::string_view text) { return all.find(text) != std::string_view::npos; }

// Visible of the object that holds it, from a value of ours. OPTIONAL_LINK: without the source, Visible stays as set.
Node follow(const char* value) {
    return rbf::make("Item", {
        rbf::make("MemberPath", {rbf::element("PathType", "PATH_LOCAL"), rbf::element("Path", "Visible")}),
        rbf::make("BindingSetup", {rbf::element("PathType", "PATH_ABSOLUTE"),
                                   rbf::element("Path", std::string(kSource) + "." + value)}),
        rbf::element("LinkAttributes", "OPTIONAL_LINK")});
}

void erase(Node& in, std::string_view name) {
    auto& c = in.children;
    c.erase(std::remove_if(c.begin(), c.end(), [&](const Node& n) { return n.name == name; }), c.end());
}

// The object's Visible, now and by the value from then on, in place of what the game had it follow.
void show(Node& object, const char* value, bool now) {
    Node* set = object.child("BindingSet");
    if (!set) {
        // Where the game's documents have it: before the layout parameters of a kind, or the name.
        auto at = std::find_if(object.children.begin(), object.children.end(), [](const Node& n) {
            return n.name == "SpecializedLayoutParams" || n.name == "DependencyLayoutParams" || n.name == "Style" || n.name == "Name";
        });
        set = &*object.children.insert(at, rbf::make("BindingSet", {rbf::make("LinkRequests", {})}));
    }
    Node* links = set->child("LinkRequests");
    if (!links) {
        set->children.push_back(rbf::make("LinkRequests", {}));
        links = &set->children.back();
    }
    auto& all = links->children;
    all.erase(std::remove_if(all.begin(), all.end(), [](const Node& n) {
        const Node* member = n.child("MemberPath");
        const Node* path = member ? member->child("Path") : nullptr;
        return path && path->text() == "Visible";
    }), all.end());
    all.push_back(follow(value));
    erase(object, "Visible");
    if (now) return;
    auto name = std::find_if(object.children.begin(), object.children.end(), [](const Node& n) { return n.name == "Name"; });
    if (name != object.children.end()) object.children.insert(name + 1, rbf::value_bool("Visible", false));
}

// A box beside the cursor with the caption at its near end. The box's middle is the cursor's height.
Node captionBox(const Node& label, bool left, const State& s) {
    constexpr double kGap = 142, kWide = 1500, kHigh = 600;  // the gap the game leaves beside its own cursor
    Node text = label;
    if (Node* params = text.child("LayoutParams")) {
        if (Node* align = params->child("horizontalAlignment")) align->set_text(left ? "HALIGN_RIGHT" : "HALIGN_LEFT");
        // The game gives it a fixed width; at the left side it has to end at the cursor, so it takes its text's.
        if (left) {
            erase(*params, "width");
            if (Node* mode = params->child("widthContentMode")) mode->set_text("CONTENT_MODE_AUTO");
        }
    }
    Node box = rbf::make_typed("Item", "rage__fwuiPanel", {
        rbf::make("LayoutParams", {
            rbf::value_double("leftMargin", left ? -(kGap + kWide) : kGap), rbf::value_double("topMargin", -kHigh / 2),
            rbf::value_double("width", kWide), rbf::value_double("height", kHigh),
            rbf::element("widthContentMode", "CONTENT_MODE_RAW"), rbf::element("heightContentMode", "CONTENT_MODE_RAW")}),
        rbf::element("Name", left ? "PAN_Vimp_Caption_Left" : "PAN_Vimp_Caption_Right"),
        rbf::make("Children", {std::move(text)})});
    show(box, left ? "_captionLeft" : "_captionRight", left == s.captionLeft);
    return box;
}

bool moveCaption(Node& root, const State& s) {
    Node* label = rbf::find_named(root, "PRE_TooltipLabel");
    Node* cursor = rbf::find_named(root, "PRE_Map_Cursor");
    if (!label || !cursor) return false;
    // The cursor's own canvas and its place on it, without its crosshair and the rule that hides that over a blip.
    Node ours = *cursor;
    erase(ours, "BindingSet");
    Node* canvas = rbf::find_named(ours, "CV_Map_Cursor");
    Node* place = rbf::find_named(ours, "PAN_Map_Cursor");
    if (!canvas || !place || !place->child("Children") || !place->child("BindingSet")) return false;
    ours.child("Name")->set_text("PRE_Vimp_Caption");
    place->child("Children")->children = {captionBox(*label, false, s), captionBox(*label, true, s)};
    place->child("Name")->set_text("PAN_Vimp_Caption");
    canvas->child("Name")->set_text("CV_Vimp_Caption");
    Node* from = rbf::parent_of(root, label);
    if (!from) return false;
    from->children.erase(from->children.begin() + (label - from->children.data()));
    cursor = rbf::find_named(root, "PRE_Map_Cursor");
    Node* objects = cursor ? rbf::parent_of(root, cursor) : nullptr;
    if (!objects) return false;
    objects->children.push_back(std::move(ours));
    return true;
}

std::mutex g_lock;
std::map<const void*, uint32_t> g_hidden;
std::atomic<bool> g_left{false};
}  // namespace

bool value(const State& s, size_t which) {
    switch (which) {
        case 0: return !(s.hidden & kBrief);
        case 1: return !(s.hidden & kProgress);
        case 2: return (s.hidden & (kBrief | kProgress)) != (kBrief | kProgress);
        case 3: return !(s.hidden & kCash);
        case 4: return s.captionLeft;
        default: return !s.captionLeft;
    }
}

Screen which(const uint8_t* data, size_t size) {
    if (!data || size < 8 || size > (4u << 20) || std::memcmp(data, "RBF0", 4) != 0) return Screen::None;
    const std::string_view all(reinterpret_cast<const char*>(data), size);
    if (contains(all, "PRE_Tab_Brief") && contains(all, "PRE_Map_Cursor")) return Screen::Main;
    if (contains(all, "SFZ_Map_Overlay") && contains(all, "STACK_Cash_Counters_Container")) return Screen::Overlay;
    return Screen::None;
}

bool build(const uint8_t* data, size_t size, const State& s, std::vector<uint8_t>& out, std::string* error) {
    const auto fail = [&](const char* why) {
        if (error) *error = why;
        return false;
    };
    const Screen screen = which(data, size);
    if (screen == Screen::None) return fail("not a layout of the map");
    Document doc;
    if (!rbf::parse(data, size, doc, error)) return false;
    if (!doc.wide) return fail("not the kind of document we know");
    if (screen == Screen::Overlay) {
        Node* cash = rbf::find_named(doc.root, "STACK_Cash_Counters_Container");
        if (!cash) return fail("no money counters");
        show(*cash, "_cash", value(s, 3));
        return rbf::write(doc, out, error);
    }
    const std::pair<const char*, size_t> parts[] = {
        {"PRE_Tab_Brief", 0}, {"PRE_Tab_Progress", 1}, {"ICON_Left", 2}, {"PAN_ClickableLeft", 2}, {"ICON_right", 2}, {"PAN_ClickableRight", 2}};
    Node* bar = rbf::find_named(doc.root, "PRE_Header_Tabs");
    if (!bar) return fail("no bar with the pages");
    for (auto [name, at] : parts) {
        Node* object = rbf::find_named(*bar, name);
        if (!object) return fail(name);
        show(*object, kValues[at], value(s, at));
    }
    if (!moveCaption(doc.root, s)) return fail("no caption or cursor");
    return rbf::write(doc, out, error);
}

const char* setVisible(const void* owner, std::string_view element, bool visible) {
    const uint32_t bit = element == "brief" ? kBrief : element == "progress" ? kProgress : element == "cash" ? kCash : 0u;
    if (!bit) return "unknown_element";
    std::lock_guard<std::mutex> hold(g_lock);
    if (visible) {
        auto it = g_hidden.find(owner);
        if (it != g_hidden.end() && !(it->second &= ~bit)) g_hidden.erase(it);
    } else {
        g_hidden[owner] |= bit;
    }
    return nullptr;
}

void release(const void* owner) {
    std::lock_guard<std::mutex> hold(g_lock);
    g_hidden.erase(owner);
}

void cursor(float x) { g_left.store(x > kCaptionFlip && x <= 3840.0f, std::memory_order_relaxed); }

State state() {
    State s;
    s.captionLeft = g_left.load(std::memory_order_relaxed);
    std::lock_guard<std::mutex> hold(g_lock);
    for (const auto& [owner, bits] : g_hidden) s.hidden |= bits;
    return s;
}

}  // namespace map_layout
