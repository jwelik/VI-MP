// A resource's own page of the pause menu that looks like the game's Settings > Control schemes: the game's own
// background and list on the left, and on the right, for the entry in focus, a title, a picture and keys with what
// they do. Drawn by the game from its own styles (pausemenu.h gives the layout; pm::Page::finish calls finish()).
#pragma once
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "third_party/modsdk/rbf.h"

namespace pause_sheet {

constexpr size_t kMostGroups = 12, kMostKeys = 24, kMostText = 96, kMostSheets = 4;

struct Picture {
    std::string name;  // the texture's and its dictionary's (map_picture::addWhole)
    uint32_t width = 0, height = 0;
};
struct Key {
    std::string cap, text;
    Picture picture;  // of the key; the cap's words in a plain one when empty
};
struct Group {
    std::string label;    // in the list
    std::string title;    // over the keys; the label when empty
    Picture picture;      // between the two columns of keys, where the game's page has the controller
    std::vector<Key> keys;
};
struct Sheet {
    std::string title;    // the menu's entry, and the page's header
    std::string heading;  // over the list; none when empty
    std::string icon;     // of the game's pausemenu_textures; Settings' own when empty
    std::vector<Group> groups;
};

// One page per resource and id. Null on success, or the reason. The menu shows it the next time it opens.
const char* set(const void* owner, std::string_view id, Sheet sheet);
void remove(const void* owner, std::string_view id);
void release(const void* owner);
std::vector<Sheet> all();

// Turns a page made from Game's subscreen (`page`, called `name`, its entries PREFAB_List_Item_Vimp_<n>) into the sheet.
bool finish(modsdk::rbf::Node& page, const std::string& name, const Sheet& sheet, std::string* error);

}  // namespace pause_sheet
