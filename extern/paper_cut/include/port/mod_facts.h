// What a mod.json says, and which mods change the same things: the part of the mods list (port/mods/mods.cpp) that
// needs nothing of the game, so that every game with the mod manager reads a mod the same way.
#pragma once

#include "port/json.h"
#include "port/mods.h"
#include "port/safe_path.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <map>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace port_mods {

struct ModOptionFacts {
  std::string key, label, note;
  int type = PORT_MOD_OPTION_BOOL;
  int min = 0, max = 1, fallback = 0;
  bool nextStart = false;
  std::vector<std::string> choices;
};

struct ModMapSpec {
  std::string name, init, files; // the map, its init script, another map's files
};

struct ModFacts {
  std::string id, name, version, author, description;
  std::string icon;  // a PNG in the mod (the mod manager); else its icon.png
  std::string error; // why it can't be used, "" if it can
  int applies = 0, appliedData = 0, appliedTweaks = 0, notApplied = 0; // mod.json "applies" (a code mod's import)
  std::vector<ModOptionFacts> options;
  std::vector<ModMapSpec> maps;
  bool luaHudOnline = false; // mod.json "lua": {"online": "hud"}
};

// What mod.json says: id, name, ..., options, the versions it is for (gameId: the one running).
inline ModFacts readModFacts(const port_json::Json& root, const char* gameId) {
  using port_json::Json;
  ModFacts mod;
  mod.id = root.str("id");
  mod.name = root.str("name");
  mod.version = root.str("version");
  mod.author = root.str("author");
  mod.description = root.str("description");
  mod.icon = root.str("icon");
  // what a GameCube code mod's import made of it (mods_install.cpp writes it): {"data": N, "tweaks": M, "left": K}
  if (const Json* a = root.get("applies"); a != nullptr && a->type == Json::Object) {
    const auto count = [a](const char* key) {
      const Json* v = a->get(key);
      return v != nullptr && v->type == Json::Number && v->n >= 0 && v->n < 1e9 ? int(v->n) : 0;
    };
    mod.applies = 1;
    mod.appliedData = count("data");
    mod.appliedTweaks = count("tweaks");
    mod.notApplied = count("left");
  }
  if (mod.id.empty()) {
    mod.error = "mod.json has no \"id\"";
  } else if (mod.id == "." || !portPathInside(mod.id.c_str()) || mod.id.find_first_of("/\\") != std::string::npos) {
    // (the id names its folders: mods_data/<id>, the cache's mod_libs/<id>)
    mod.error = "mod.json's \"id\" can't be a folder's name (no / \\ or :)";
  }
  // "options": [{"key", "label", "type": "bool"|"int"|"choice", "default",
  // "min", "max", "choices": [...]}], for the mod's code (api->optionInt)
  if (const Json* options = root.get("options"); options != nullptr && options->type == Json::Array) {
    for (const Json& o : options->items) {
      ModOptionFacts opt;
      opt.key = o.str("key");
      opt.label = o.str("label").empty() ? opt.key : o.str("label");
      opt.note = o.str("note");
      if (const Json* r = o.get("restart"); r != nullptr && r->type == Json::Bool) {
        opt.nextStart = r->b;
      }
      const std::string type = o.str("type");
      // a JSON number as an int: within int's range (1e20 cast was undefined), NaN 0
      auto toInt = [](const Json* v, int fallback) {
        if (v == nullptr || v->type != Json::Number || std::isnan(v->n)) {
          return fallback;
        }
        return int(std::clamp(v->n, -2147483647.0, 2147483647.0));
      };
      if (const Json* d = o.get("default"); d != nullptr) {
        opt.fallback = d->type == Json::Bool ? int(d->b) : toInt(d, 0);
      }
      if (type == "int") {
        opt.type = PORT_MOD_OPTION_INT;
        opt.min = toInt(o.get("min"), 0);
        opt.max = toInt(o.get("max"), 100);
        if (opt.min > opt.max) {
          std::swap(opt.min, opt.max);
        }
      } else if (type == "choice") {
        opt.type = PORT_MOD_OPTION_CHOICE;
        if (const Json* c = o.get("choices"); c != nullptr && c->type == Json::Array) {
          for (const Json& item : c->items) {
            opt.choices.push_back(item.s);
          }
        }
        opt.max = std::max(0, int(opt.choices.size()) - 1);
      }
      if (!opt.key.empty()) {
        mod.options.push_back(std::move(opt));
      }
    }
  }
  // "maps": {"gor_99": {"init": "script", "files": "gor_01"}} (or just the
  // init script's name): a map's init script, a new map's files
  if (const Json* maps = root.get("maps"); maps != nullptr && maps->type == Json::Object) {
    for (const auto& [name, spec] : maps->fields) {
      if (spec.type == Json::String) {
        mod.maps.push_back({name, spec.s, {}});
      } else if (spec.type == Json::Object) {
        mod.maps.push_back({name, spec.str("init"), spec.str("files")});
      }
    }
  }
  // "lua": {"online": "hud"}: its Lua only draws, so it may run online whatever the other player has
  if (const Json* lua = root.get("lua"); lua != nullptr && lua->type == Json::Object) {
    mod.luaHudOnline = lua->str("online") == "hud";
  }
  if (const Json* games = root.get("games"); games != nullptr && games->type == Json::Array) {
    bool found = false;
    for (const Json& g : games->items) {
      found |= g.type == Json::String && g.s == gameId;
    }
    if (!found) {
      mod.error = std::string("is not for this version (") + gameId + ")";
    }
  }
  return mod;
}

// One thing a mod changes: what makes two mods' the same (a lower-case path,
// a texture's key, a patched address), and its name for display.
struct ModChange {
  std::string key, label;
  int kind = 0; // hooks: 0 pre, 1 post, 2 replace
};

// The things of one kind (PORT_MOD_CHANGE_*) that a mod and another one both change.
struct ModClash {
  size_t mod = 0, other = 0; // their places in the list
  int count = 0;
  int wins = 0;     // as PortModConflict's
  std::string what; // the first few, for display
};

// Conflicts: the mods changing the same thing, in list order. changes: each mod's of this kind, NULL for a mod that
// isn't in use.
inline std::vector<ModClash> findModClashes(const std::vector<const std::vector<ModChange>*>& changes, int kind) {
  std::unordered_map<std::string, std::vector<std::pair<size_t, const ModChange*>>> owners;
  for (size_t i = 0; i < changes.size(); i++) {
    if (changes[i] == nullptr) {
      continue;
    }
    for (const ModChange& c : *changes[i]) {
      auto& list = owners[c.key];
      if (list.empty() || list.back().first != i) { // a patch may write one place twice
        list.push_back({i, &c});
      }
    }
  }
  // per mod pair: how many, the first few
  std::map<std::pair<size_t, size_t>, ModClash> pairs;
  for (const auto& [key, list] : owners) {
    for (size_t a = 0; a < list.size(); a++) {
      for (size_t b = 0; b < list.size(); b++) {
        // messages for two different languages ("DE/tag", "FR/tag") don't meet
        const std::string& la = list[a].second->label;
        const std::string& lb = list[b].second->label;
        if (a == b || (kind == PORT_MOD_CHANGE_MESSAGE && la.find('/') != std::string::npos &&
                       lb.find('/') != std::string::npos && la.substr(0, la.find('/')) != lb.substr(0, lb.find('/')))) {
          continue;
        }
        ModClash& c = pairs[{list[a].first, list[b].first}];
        c.count++;
        // hooks: pre and post hooks both run; of two replacements, the first's
        c.wins = kind == PORT_MOD_CHANGE_HOOK ? !(list[a].second->kind == 2 && list[b].second->kind == 2) || a < b
                                              : a < b;
        if (c.count <= 3) {
          c.what += (c.what.empty() ? "" : ", ") + list[a].second->label;
        }
      }
    }
  }
  std::vector<ModClash> out;
  for (auto& [ab, c] : pairs) {
    c.mod = ab.first;
    c.other = ab.second;
    if (c.count > 3) {
      c.what += ", ...";
    }
    out.push_back(std::move(c));
  }
  return out;
}

} // namespace port_mods
