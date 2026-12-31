#pragma once

#include "mealkit/core/Reflect.h"

// Crafting (docs/index.md): a stock of materials, recipes that turn some into others after a time, and a queue of what is being
// made. The recipes are the Book (from the .recipe files, not state). The state (Bench) is integers only, so it hashes,
// snapshots and rolls back like any other field: in a Pawn for each player's own bench, in WorldState for a shared one.
// Materials are whatever the recipes name. What one of them does in the game is the game's job.
namespace crafting {

using mealkit::u32;
using mealkit::u8;

inline constexpr u32 kMaxRecipes = 32;
inline constexpr u32 kMaxMaterials = 32;
inline constexpr u32 kMaxParts = 4; // inputs, and outputs, per recipe
inline constexpr u32 kQueue = 4;
inline constexpr u32 kMaxStock = 999999u;
inline constexpr u32 kNone = 0xFFFFFFFFu;

struct Part {
    u32 material = 0;
    u32 count = 0; // 0: unused
};

struct Recipe {
    Part in[kMaxParts];
    Part out[kMaxParts];
    u32 ticks = 0; // 0: made at once
};

struct Book {
    Recipe recipe[kMaxRecipes];
    u32 recipes = 0;
    u32 materials = 0;
};

MEALKIT_STRUCT(Job) {
    MEALKIT_FIELD(u32, recipe, 0, "Recipe number + 1 (0: free)");
    MEALKIT_FIELD(u32, times, 0, "How many still to make");
    MEALKIT_FIELD(u32, done, 0, "Ticks spent on the one being made");
};

// The queue is in order: job[0] is being made, the free places are at the end
MEALKIT_STRUCT(Bench) {
    MEALKIT_ARRAY(u32, kMaxMaterials, stock, "Materials");
    MEALKIT_ARRAY(Job, kQueue, job, "Queue");
};

MEALKIT_ENUM(Result, u8, Ok, Missing, QueueFull, Unknown)

inline u32 have(const Bench& b, u32 material) { return material < kMaxMaterials ? b.stock[material] : 0; }

// Adds materials, stopping at kMaxStock. False when nothing changed.
inline bool add(Bench& b, u32 material, u32 count) {
    if (material >= kMaxMaterials || !count || b.stock[material] >= kMaxStock) return false;
    const u32 room = kMaxStock - b.stock[material];
    b.stock[material] += count < room ? count : room;
    return true;
}

// Takes the whole count or nothing
inline bool remove(Bench& b, u32 material, u32 count) {
    if (material >= kMaxMaterials || !count || b.stock[material] < count) return false;
    b.stock[material] -= count;
    return true;
}

// How many times a recipe's inputs are in stock
inline u32 craftable(const Bench& b, const Book& book, u32 recipe) {
    if (recipe >= book.recipes) return 0;
    u32 times = kMaxStock;
    bool any = false;
    for (const Part& p : book.recipe[recipe].in) {
        if (!p.count) continue;
        any = true;
        const u32 n = have(b, p.material) / p.count;
        if (n < times) times = n;
    }
    return any ? times : 0;
}

// The queue place craft() would use (kNone: full). The same recipe as the last job joins it.
inline u32 place(const Bench& b, u32 recipe) {
    for (u32 i = 0; i < kQueue; ++i) {
        if (b.job[i].recipe) continue;
        return i && b.job[i - 1].recipe == recipe + 1 ? i - 1 : i;
    }
    return b.job[kQueue - 1].recipe == recipe + 1 ? kQueue - 1 : kNone;
}

// Takes the inputs for `times` and queues them. All of it or nothing.
inline Result craft(Bench& b, const Book& book, u32 recipe, u32 times = 1) {
    if (recipe >= book.recipes || !times) return Result::Unknown;
    if (craftable(b, book, recipe) < times) return Result::Missing;
    const u32 at = place(b, recipe);
    if (at == kNone || b.job[at].times > kMaxStock - times) return Result::QueueFull;
    for (const Part& p : book.recipe[recipe].in)
        if (p.count) b.stock[p.material] -= p.count * times;
    b.job[at].recipe = recipe + 1;
    b.job[at].times += times;
    return Result::Ok;
}

namespace detail {
inline void drop(Bench& b, u32 at) {
    for (u32 i = at; i + 1 < kQueue; ++i) b.job[i] = b.job[i + 1];
    b.job[kQueue - 1] = {};
}
} // namespace detail

// Takes every job of a recipe out of the queue and gives the inputs back, also for the one half made (kNone: every job)
inline bool cancel(Bench& b, const Book& book, u32 recipe = kNone) {
    bool changed = false;
    for (u32 i = 0; i < kQueue;) {
        const Job job = b.job[i];
        if (!job.recipe || (recipe != kNone && job.recipe != recipe + 1)) {
            ++i;
            continue;
        }
        if (job.recipe <= book.recipes)
            for (const Part& p : book.recipe[job.recipe - 1].in)
                if (p.count) add(b, p.material, p.count * job.times);
        detail::drop(b, i);
        changed = true;
    }
    return changed;
}

// Once per tick. Returns the recipe one of which was finished (kNone: nothing). At most one per tick, also with time 0.
inline u32 step(Bench& b, const Book& book) {
    Job& job = b.job[0];
    if (!job.recipe) return kNone;
    const u32 recipe = job.recipe - 1;
    if (recipe >= book.recipes) {
        detail::drop(b, 0);
        return kNone;
    }
    if (++job.done < book.recipe[recipe].ticks) return kNone;
    for (const Part& p : book.recipe[recipe].out)
        if (p.count) add(b, p.material, p.count);
    job.done = 0;
    if (!--job.times) detail::drop(b, 0);
    return recipe;
}

// 0..1 of the one being made
inline mealkit::f32 progress(const Bench& b, const Book& book) {
    const Job& job = b.job[0];
    if (!job.recipe || job.recipe > book.recipes || !book.recipe[job.recipe - 1].ticks) return 0.0f;
    return static_cast<mealkit::f32>(job.done) / static_cast<mealkit::f32>(book.recipe[job.recipe - 1].ticks);
}

} // namespace crafting
