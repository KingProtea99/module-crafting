// A workbench: gather materials, queue recipes and watch them being made.
#include "crafting/sim/Crafting.h"

#include "mealkit/editor/ModuleDemo.h"

namespace {

using mealkit::u32;
using namespace crafting;

enum Material : u32 { kLog, kCoal, kPlank, kTorch, kChest, kMaterials };
constexpr const char* kNames[kMaterials] = {"log", "coal", "plank", "torch", "chest"};
constexpr const char* kTitles[] = {"Planks", "Torches", "Chest"};

Book demoBook() {
    const u32 rate = mealkit::reflect::tickRate();
    Book book;
    book.materials = kMaterials;
    book.recipes = 3;
    book.recipe[0] = {{{kLog, 1}}, {{kPlank, 4}}, rate};
    book.recipe[1] = {{{kPlank, 1}, {kCoal, 1}}, {{kTorch, 3}}, rate};
    book.recipe[2] = {{{kPlank, 8}}, {{kChest, 1}}, rate * 2};
    return book;
}

} // namespace

MEALKIT_MODULE_DEMO(crafting_demo, "crafting", "Gather materials and queue things to make") {
    static mealkit::editor::ModuleDemo demo = mealkit::editor::ModuleDemo::atGameRate();
    static Book book;
    static Bench bench;

    const u32 steps = demo.begin(window, "Recipes turn materials into others after a time. The recipes are text files; the bench is game state.");
    if (demo.restarted()) {
        book = demoBook();
        bench = {};
        add(bench, kLog, 3);
        add(bench, kCoal, 2);
    }
    for (u32 i = 0; i < steps; ++i) {
        demo.nextTick();
        const u32 made = step(bench, book);
        if (made != kNone) demo.event("made: %s", kTitles[made]);
    }

    demo.beginMain();
    demo.section("Recipes");
    if (ImGui::BeginTable("##recipes", 3, ImGuiTableFlags_BordersInnerH | ImGuiTableFlags_PadOuterX)) {
        ImGui::TableSetupColumn("##what", ImGuiTableColumnFlags_WidthFixed, ImGui::GetFontSize() * 6.0f);
        ImGui::TableSetupColumn("##needs", ImGuiTableColumnFlags_WidthStretch);
        ImGui::TableSetupColumn("##craft", ImGuiTableColumnFlags_WidthFixed, ImGui::GetFontSize() * 6.0f);
        for (u32 i = 0; i < book.recipes; ++i) {
            ImGui::PushID(static_cast<int>(i));
            ImGui::TableNextRow(ImGuiTableRowFlags_None, ImGui::GetFontSize() * 2.0f);
            ImGui::TableNextColumn();
            ImGui::TextUnformatted(kTitles[i]);
            ImGui::TableNextColumn();
            std::string needs;
            for (const Part& p : book.recipe[i].in)
                if (p.count) needs += std::string(kNames[p.material]) + " " + std::to_string(have(bench, p.material)) + " / " + std::to_string(p.count) + "    ";
            ImGui::TextDisabled("%s", needs.c_str());
            ImGui::TableNextColumn();
            ImGui::BeginDisabled(!craftable(bench, book, i) || place(bench, i) == kNone);
            if (demo.button("Craft", -FLT_MIN) && craft(bench, book, i) == Result::Ok) demo.event("queued: %s", kTitles[i]);
            ImGui::EndDisabled();
            ImGui::PopID();
        }
        ImGui::EndTable();
    }
    demo.section("Queue");
    char words[64];
    for (u32 q = 0; q < kQueue; ++q) {
        const Job& job = bench.job[q];
        if (job.recipe) std::snprintf(words, sizeof(words), "%s x%u", kTitles[job.recipe - 1], job.times);
        else std::snprintf(words, sizeof(words), "empty");
        demo.bar(q == 0 ? progress(bench, book) : 0.0f, words);
    }
    demo.endMain();

    demo.beginSide();
    demo.section("Do something");
    if (demo.button("Chop wood (+3 logs)", -FLT_MIN) && add(bench, kLog, 3)) demo.event("got 3 logs");
    if (demo.button("Mine coal (+2)", -FLT_MIN) && add(bench, kCoal, 2)) demo.event("got 2 coal");
    if (demo.button("Cancel everything", -FLT_MIN) && cancel(bench, book)) demo.event("cancelled: materials are back");
    demo.section("In stock");
    for (u32 m = 0; m < kMaterials; ++m) ImGui::Text("%s  %u", kNames[m], have(bench, m));
    demo.endSide();

    demo.lookFor({{"Queue Planks three times", "The same recipe joins one place in the queue."},
                  {"Cancel everything", "The materials come back, also for the one half made."}});
    demo.events();
    demo.code("crafting::craft(slot.bench, book, press.recipe);   // from the player's confirmed command\n"
              "const u32 made = crafting::step(slot.bench, book); // every tick");
}
