// Registers crafting for module composition (docs/index.md "Designer surface")
#include "crafting/sim/CraftingSystem.h"

#include "mealkit/core/Hash.h"
#include "mealkit/core/SystemRegistry.h"
#include "mealkit/core/TextFormat.h"

namespace crafting {

using mealkit::f32;
using mealkit::u64;
using mealkit::systems::Components;
using mealkit::systems::Context;
using mealkit::systems::FileNames;
using mealkit::systems::kNoObject;
using mealkit::systems::SourceFile;

namespace {

inline constexpr mealkit::text::Format kFormat{"recipe", 1};

enum Event : u32 { kStarted, kCrafted, kRefused };
enum Action : u32 { kAdd, kRemove, kCraft, kCancel };

bool number(std::string_view text, u32& out) {
    u64 value = 0;
    if (text.empty()) return false;
    for (const char c : text) {
        if (c < '0' || c > '9') return false;
        value = value * 10 + static_cast<u64>(c - '0');
        if (value > kMaxStock) return false;
    }
    out = static_cast<u32>(value);
    return true;
}

// Seconds with up to 3 decimals, to ticks without floats (the same on every peer), rounded up
bool seconds(std::string_view text, u32& ticks) {
    const size_t dot = text.find('.');
    u32 whole = 0, fraction = 0;
    if (!number(text.substr(0, dot), whole) || whole > 3600) return false;
    u32 scale = 1;
    if (dot != std::string_view::npos) {
        const std::string_view rest = text.substr(dot + 1);
        if (rest.size() > 3 || !number(rest, fraction)) return false;
        for (size_t i = 0; i < rest.size(); ++i) scale *= 10;
    }
    const u64 rate = mealkit::reflect::tickRate();
    ticks = static_cast<u32>((static_cast<u64>(whole * scale + fraction) * rate + scale - 1) / scale);
    return true;
}

} // namespace

bool read(Files& out, const std::vector<SourceFile>& files, FileNames& names, std::vector<std::string>& errors) {
    const size_t before = errors.size();
    out = {};
    for (const SourceFile& f : files) {
        std::vector<mealkit::text::Block> blocks;
        mealkit::text::readBlocks(f.text, kFormat, f.asset, "recipe", blocks, errors);
        for (const mealkit::text::Block& b : blocks) {
            const std::string where = f.asset + "(" + std::to_string(b.line) + "): ";
            if (out.recipe(b.name) != kNone) {
                errors.push_back(where + "another file has a recipe '" + b.name + "' too");
                continue;
            }
            if (out.book.recipes >= kMaxRecipes) {
                errors.push_back(where + "more than " + std::to_string(kMaxRecipes) + " recipes");
                continue;
            }
            Recipe recipe;
            std::string title = b.name;
            u32 ins = 0, outs = 0;
            for (const auto& [key, value] : b.fields) {
                if (key == "title") {
                    title = value;
                    continue;
                }
                if (key == "seconds" && seconds(value, recipe.ticks)) continue;
                const bool input = key == "in";
                if (input || key == "out") {
                    std::string_view rest;
                    const std::string_view name = mealkit::text::firstWord(value, rest);
                    u32 count = 1;
                    if (!name.empty() && (rest.empty() || number(rest, count)) && count) {
                        u32 material = out.material(name);
                        if (material == kNone) {
                            if (out.materials.size() >= kMaxMaterials) {
                                errors.push_back(where + "more than " + std::to_string(kMaxMaterials) + " materials");
                                continue;
                            }
                            material = static_cast<u32>(out.materials.size());
                            out.materials.emplace_back(name);
                        }
                        u32& n = input ? ins : outs;
                        if (n >= kMaxParts) {
                            errors.push_back(where + "more than " + std::to_string(kMaxParts) + " '" + key + "' lines");
                            continue;
                        }
                        Part* parts = input ? recipe.in : recipe.out;
                        bool twice = false;
                        for (u32 i = 0; i < n; ++i) twice = twice || parts[i].material == material;
                        if (twice) errors.push_back(where + "'" + std::string(name) + "' is on two '" + key + "' lines");
                        parts[n++] = {material, count};
                        continue;
                    }
                }
                errors.push_back(where + "can't read '" + key + " " + value + "'");
            }
            if (!ins || !outs) errors.push_back(where + "'" + b.name + "' needs an 'in' and an 'out'");
            out.book.recipe[out.book.recipes++] = recipe;
            out.recipes.push_back(b.name);
            out.titles.push_back(title);
        }
    }
    out.book.materials = static_cast<u32>(out.materials.size());
    if (errors.size() != before) out = {}; // a broken set makes nothing rather than half of it
    mealkit::Hasher h;
    for (const std::string& n : out.recipes) h.bytes(n.data(), n.size() + 1);
    h.bytes("|", 1);
    for (const std::string& n : out.materials) h.bytes(n.data(), n.size() + 1);
    out.numbering = static_cast<u32>(h.value ^ (h.value >> 32));
    // A recipe may carry the name of what it makes (recipe plank: out plank): listed once
    names.with = out.recipes;
    for (const std::string& m : out.materials)
        if (out.recipe(m) == kNone) names.with.push_back(m);
    names.events = names.with;
    return errors.size() == before;
}

namespace {

void attach(Context& c, Crafting& s, u32) {
    s = {};
    s.files = c.dataAs<Files>().numbering;
}

// Recipes or materials added, removed or renamed while the match runs (solo play) are numbered differently: the bench starts over
void follow(Context& c, Crafting& s, u32 slot) {
    if (s.files != c.dataAs<Files>().numbering) attach(c, s, slot);
}

void stepAll(Context& c, Components<Crafting> all) {
    const Files& files = c.dataAs<Files>();
    all.forEach([&](Crafting& s, u32 slot) {
        follow(c, s, slot);
        const u32 made = step(s.bench, files.book);
        if (made != kNone) c.emit(kCrafted, slot, kNoObject, 1.0f, files.recipes[made].c_str());
    });
}

// Context::name: a material (add, remove) or a recipe (craft, cancel). amount: how many.
bool act(Context& c, Crafting& s, u32 slot, u32 action, f32 amount) {
    const Files& files = c.dataAs<Files>();
    follow(c, s, slot);
    if (!c.name) return false;
    if (action == kCancel) {
        const u32 recipe = files.recipe(c.name);
        return recipe != kNone && cancel(s.bench, files.book, recipe);
    }
    if (!(amount >= 1.0f && amount < 1e6f)) return false; // const-ok: above any count
    const u32 n = static_cast<u32>(amount);
    switch (action) {
    case kAdd: {
        const u32 material = files.material(c.name);
        return material != kNone && add(s.bench, material, n);
    }
    case kRemove: {
        const u32 material = files.material(c.name);
        return material != kNone && remove(s.bench, material, n);
    }
    case kCraft: {
        const u32 recipe = files.recipe(c.name);
        if (recipe == kNone) return false;
        const Result r = craft(s.bench, files.book, recipe, n);
        c.emit(r == Result::Ok ? kStarted : kRefused, slot, kNoObject, static_cast<f32>(n), files.recipes[recipe].c_str());
        return r == Result::Ok;
    }
    default: return false;
    }
}

} // namespace

MEALKIT_SYSTEM(crafting, "crafting") {
    system.component<Crafting>();
    system.files<Files, &read>("recipe", ".recipe");
    system.events = {"started", "crafted", "refused"};
    system.actions = {"add", "remove", "craft", "cancel"};
    system.named = {"add", "remove", "craft", "cancel"};
    system.onInit<Crafting, &attach>();
    system.onStep<Crafting, &stepAll>();
    system.onAct<Crafting, &act>();
}

} // namespace crafting
