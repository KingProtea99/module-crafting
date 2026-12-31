#pragma once

#include "crafting/sim/CraftingSystem.h"

#include <string>

// Crafting screen values for a view model (assets/ui/crafting_window.ui). Fill it every frame with fill(); when a row is
// pressed, ask the simulation to craft recipe `index`.
namespace crafting {

MEALKIT_STRUCT(RowVm) {
    MEALKIT_FIELD(std::string, title, {}, "What is made");
    MEALKIT_FIELD(std::string, needs, {}, "Inputs, \"wood 3 / 2   stone 0 / 1\" (have / needed)");
    MEALKIT_FIELD(u32, index, 0, "Recipe number");
    MEALKIT_FIELD(bool, blocked, false, "Can't be done now (shown dimmed)");
    MEALKIT_FIELD(bool, can, false, "Can be queued now");
};

MEALKIT_VIEWMODEL(CraftingVm) {
    MEALKIT_FIELD(bool, open, false, "The screen is shown");
    MEALKIT_FIELD(bool, busy, false, "Something is being made");
    MEALKIT_FIELD(std::string, making, {}, "What, \"Plank x3\"");
    MEALKIT_FIELD(mealkit::f32, progress, 0.0f, "0..1 of the one being made");
    MEALKIT_LIST(RowVm, rows, kMaxRecipes, "Recipes");
};

// The strings file line of a key when there is one, otherwise the text itself. `strings` has has(key) and get(key).
template <class Strings>
inline std::string textOf(const Strings& strings, const std::string& key) {
    if (strings.has(key)) return std::string(strings.get(key));
    return key;
}

template <class Strings>
inline void fill(CraftingVm& vm, const Bench& bench, const Files& files, const Strings& strings) {
    const Job& job = bench.job[0];
    vm.busy = job.recipe && job.recipe <= files.book.recipes;
    vm.making = vm.busy ? textOf(strings, files.titles[job.recipe - 1]) + " x" + std::to_string(job.times) : std::string();
    vm.progress = progress(bench, files.book);
    vm.rowsCount = 0;
    for (u32 i = 0; i < files.book.recipes; ++i) {
        RowVm& row = vm.rows[vm.rowsCount++];
        row.title = textOf(strings, files.titles[i]);
        row.needs.clear();
        for (const Part& p : files.book.recipe[i].in) {
            if (!p.count) continue;
            if (!row.needs.empty()) row.needs += "   ";
            row.needs += textOf(strings, files.materials[p.material]) + " " + std::to_string(have(bench, p.material)) + " / " + std::to_string(p.count);
        }
        row.index = i;
        row.can = craftable(bench, files.book, i) > 0 && place(bench, i) != kNone;
        row.blocked = !row.can;
    }
}

} // namespace crafting
