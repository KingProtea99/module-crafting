// Crafting module tests: loading and its problems, stock, the queue, cancelling, the registered system, the screen's values, the example.
#include "crafting/sim/CraftingSystem.h"
#include "crafting/view/CraftingView.h"

#include "mealkit/core/Composition.h"
#include "mealkit/core/Hash.h"
#include "mealkit/platform/Paths.h"

#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <type_traits>

static int g_failed = 0;
#define CHECK(x)                                                                                                       \
    do {                                                                                                               \
        if (!(x)) {                                                                                                    \
            std::printf("%s(%d): FAIL %s\n", __FILE__, __LINE__, #x);                                                  \
            ++g_failed;                                                                                                \
        }                                                                                                              \
    } while (0)

using namespace crafting;
using mealkit::f32;
namespace sys = mealkit::systems;

static_assert(std::is_trivially_copyable_v<Bench> && !mealkit::reflect::hasStringField<Bench>());

struct NoStrings {
    bool has(const std::string&) const { return false; }
    std::string get(const std::string&) const { return {}; }
};

static bool mentions(const std::vector<std::string>& errors, const char* text) {
    for (const std::string& e : errors)
        if (e.find(text) != std::string::npos) return true;
    return false;
}

static void rules() {
    Book book;
    book.recipes = 3;
    book.materials = 3;
    book.recipe[0].in[0] = {0, 2}; // 2 of material 0 -> 3 of material 1, 3 ticks
    book.recipe[0].out[0] = {1, 3};
    book.recipe[0].ticks = 3;
    book.recipe[1].in[0] = {1, 1}; // at once
    book.recipe[1].out[0] = {2, 1};
    book.recipe[2].in[0] = {0, 1};
    book.recipe[2].out[0] = {2, 1};

    Bench b;
    CHECK(craft(b, book, 0) == Result::Missing && step(b, book) == kNone);
    CHECK(add(b, 0, 10) && craftable(b, book, 0) == 5 && craft(b, book, 0, 6) == Result::Missing && b.stock[0] == 10);
    CHECK(craft(b, book, 0, 2) == Result::Ok && b.stock[0] == 6 && craft(b, book, 0) == Result::Ok && b.job[0].times == 3 && !b.job[1].recipe);
    CHECK(step(b, book) == kNone && step(b, book) == kNone && progress(b, book) > 0.6f && step(b, book) == 0 && b.stock[1] == 3 && b.job[0].times == 2);
    step(b, book);
    CHECK(cancel(b, book) && b.stock[0] == 8 && !b.job[0].recipe && !cancel(b, book));

    // Four different jobs fill the queue; the last one's recipe can still join it
    CHECK(craft(b, book, 0) == Result::Ok && craft(b, book, 2) == Result::Ok && craft(b, book, 0) == Result::Ok && craft(b, book, 2) == Result::Ok);
    CHECK(craft(b, book, 1) == Result::QueueFull && craft(b, book, 2) == Result::Ok && b.job[3].times == 2 && b.stock[1] == 3);
    CHECK(cancel(b, book, 0) && b.job[0].recipe == 3 && b.job[1].recipe == 3 && !b.job[2].recipe);
    CHECK(craft(b, book, 1) == Result::Ok && b.job[2].recipe == 2);
    CHECK(step(b, book) == 2 && step(b, book) == 2 && step(b, book) == 2 && step(b, book) == 1 && step(b, book) == kNone);
    CHECK(craft(b, book, 9) == Result::Unknown && craft(b, book, 0, 0) == Result::Unknown && !add(b, 99, 1) && !remove(b, 0, 999999));
    CHECK(add(b, 0, 0xFFFFFFFFu) && b.stock[0] == kMaxStock && !add(b, 0, 1));
}

static void loading() {
    Files files;
    sys::FileNames names;
    std::vector<std::string> errors;
    CHECK(read(files, {{"recipe/a.recipe", "@format recipe 1\nrecipe plank\n  in log\n  out plank 4\n  seconds 1.5\n"}}, names, errors));
    CHECK(files.book.recipes == 1 && files.book.materials == 2 && files.book.recipe[0].in[0].count == 1);
    CHECK(files.book.recipe[0].ticks == mealkit::reflect::tickRate() * 3 / 2 && names.with.size() == 2);
    const char* bad = "@format recipe 1\nrecipe a\n  in x 0\n  seconds -1\nrecipe b\n  in x 1\n  in x 2\n  out y 1\n";
    CHECK(!read(files, {{"recipe/bad.recipe", bad}}, names, errors) && files.book.recipes == 0);
    CHECK(mentions(errors, "can't read 'in x 0'") && mentions(errors, "can't read 'seconds -1'"));
    CHECK(mentions(errors, "'a' needs an 'in' and an 'out'") && mentions(errors, "two 'in' lines"));
}

static void composed() {
    namespace fs = std::filesystem;
    const fs::path dir = fs::temp_directory_path() / "mealkit_crafting_tests";
    fs::remove_all(dir);
    fs::create_directories(dir / "assets/recipe");
    std::ofstream(dir / "assets/recipe/a.recipe", std::ios::binary) << "@format recipe 1\nrecipe plank\n  in log 1\n  out plank 4\n";
    const std::string before = mealkit::projectRoot();
    mealkit::setProjectRoot(dir.string());

    sys::Composition composition;
    std::vector<std::string> errors;
    CHECK(sys::parseComposition("@format compose 1\nkind Match\n  use crafting\norder\n  crafting\n", "game.compose", composition, errors));
    sys::Runner runner;
    sys::ComponentStore parts;
    CHECK(runner.setup(composition, {}, parts, errors));
    for (const std::string& e : errors) std::printf("%s\n", e.c_str());
    const Crafting* s = craftingOf(parts);
    const auto act = [&](const char* action, f32 amount, const char* with) { return runner.actMatch(parts, "crafting", action, amount, 1, with); };
    runner.clearEvents();
    CHECK(s && !act("craft", 1, "plank") && act("add", 3, "log") && !act("add", 1, "plank2") && act("craft", 2, "plank") && s->bench.stock[0] == 1);
    runner.step(parts, 2);
    CHECK(runner.events().size() == 3 && std::strcmp(runner.events()[2].event.name, "plank") == 0 && s->bench.stock[1] == 4);
    CHECK(act("cancel", 1, "plank") && s->bench.stock[0] == 2 && act("remove", 2, "log") && !act("remove", 1, "log") && !act("add", 0, "log"));

    mealkit::setProjectRoot(before);
    fs::remove_all(dir);
}

static void screen(const std::string& moduleFolder) {
    std::ifstream in(moduleFolder + "/docs/examples/camp.recipe", std::ios::binary);
    std::stringstream text;
    text << in.rdbuf();
    Files files;
    sys::FileNames names;
    std::vector<std::string> errors;
    CHECK(read(files, {{"recipe/camp.recipe", text.str()}}, names, errors) && errors.empty() && files.book.recipes == 2);
    Bench b;
    add(b, files.material("log"), 2);
    CraftingVm vm;
    fill(vm, b, files, NoStrings{});
    CHECK(!vm.busy && vm.rowsCount == 2 && vm.rows[0].title == "Planks" && vm.rows[0].needs == "log 2 / 1" && vm.rows[0].can && !vm.rows[1].can);
    craft(b, files.book, 0, 2);
    fill(vm, b, files, NoStrings{});
    CHECK(vm.busy && vm.making == "Planks x2" && vm.rows[1].needs == "plank 0 / 1   coal 0 / 1");
}

int main() {
    rules();
    loading();
    composed();
    screen(CRAFTING_MODULE_DIR);
    if (g_failed) {
        std::printf("%d check(s) failed\n", g_failed);
        return 1;
    }
    std::printf("crafting tests passed\n");
    return 0;
}
