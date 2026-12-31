#pragma once

#include "crafting/sim/Crafting.h"

#include "mealkit/core/Composition.h"

#include <string>
#include <string_view>
#include <vector>

// The registered system (sim/CraftingSystem.cpp, docs/index.md "Designer surface"): its recipes are the project's assets/recipe/*.recipe files
namespace crafting {

// What the files hold. View code reads it with runner.fileData<crafting::Files>("crafting")
struct Files {
    Book book;
    u32 numbering = 0;                  // changes when recipes or materials are numbered differently
    std::vector<std::string> recipes;   // recipe names
    std::vector<std::string> titles;    // per recipe: what the screen shows (a strings key or the text)
    std::vector<std::string> materials; // material names, in the order first seen

    u32 recipe(std::string_view name) const {
        for (u32 i = 0; i < recipes.size(); ++i)
            if (recipes[i] == name) return i;
        return kNone;
    }
    u32 material(std::string_view name) const {
        for (u32 i = 0; i < materials.size(); ++i)
            if (materials[i] == name) return i;
        return kNone;
    }
};

// Reads .recipe texts. Also usable without composition.
bool read(Files& out, const std::vector<mealkit::systems::SourceFile>& files, mealkit::systems::FileNames& names, std::vector<std::string>& errors);

// State of the registered system
MEALKIT_STRUCT(Crafting) {
    MEALKIT_FIELD(Bench, bench, {}, "Bench");
    MEALKIT_FIELD(u32, files, 0, "Which recipe files the numbers belong to");
};

inline const Crafting* craftingOf(const mealkit::systems::ComponentStore& parts, const char* kind = mealkit::systems::kMatchKind, u32 slot = 0) {
    return parts.find<Crafting>(kind, slot, "crafting");
}

} // namespace crafting
