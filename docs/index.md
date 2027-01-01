# Crafting

Recipes written as text: materials go in, something else comes out after a while. A queue of four jobs, and cancelling gives the materials back.

- Version 0.1.2, engine 0.9.74 or later, requires the `sim` engine module
- State: `crafting::Bench`
- Code: `sim/Crafting.h` (rules), `sim/CraftingSystem.cpp` (registered system), `view/CraftingView.h` (screen), `editor/Demo.cpp` (demo in the editor)

## Adding

```
tools\module.ps1 add -Project <your project> crafting
```

Copy `modules/crafting/docs/examples/camp.recipe` to your project's `assets/recipe/` and edit it.

## Writing recipes

```
@format recipe 1

recipe torch
  title Torch
  in plank 1
  in coal 1
  out torch 3
  seconds 1.5
```

| Line | Meaning |
|---|---|
| `in` | A material and how many (1 when left out). 1 to 4 lines |
| `out` | What comes out. 1 to 4 lines |
| `seconds` | How long one takes. Left out: made on the next tick |
| `title` | What the screen shows: a strings key or the text |

Materials are whatever the recipes name (up to 32). At most 32 recipes. A mistake is reported with its file and line, and there are then no recipes at all.

## Designer surface

```
kind Pawn
  use crafting
order
  crafting
```

Under `kind Match` instead, the team shares one bench.

| | Names |
|---|---|
| Events | `started`, `crafted`, `refused`. `from` picks a recipe. A row's amount is multiplied by the times queued for `started` and `refused`, by 1 for `crafted` |
| Actions | `add`, `remove` (with a material, amount), `craft` (with a recipe, amount times), `cancel` (with a recipe) |

**Respawns.** On `kind Pawn`, the materials and the queue belong to that one character object. If your game makes a new Pawn at every respawn (projects from the templates do after a fall), the new one starts over. Either let the same Pawn come back, as `health` does with `respawn`, or have the game declare a `Player` kind and put the system there. That takes a little code: `systems.setup(composition, {"Pawn", "Player"}, ...)`, `systems.place(state.parts, "Player", slot, tick)` for every player at match start and when one joins, and `mealkit::sim::Id<PlayerSlot>{slot, 1}` as the id for `systems.act`. A flow row stays with the object that reported the event, so it does not reach from a `Pawn` system to a `Player` system.

## From code

```cpp
#include "crafting/sim/CraftingSystem.h"
MEALKIT_FIELD(crafting::Bench, bench, {}, "Bench");

crafting::add(state.bench, files.material("log"), 1);
crafting::craft(state.bench, files.book, files.recipe("plank"));
const auto made = crafting::step(state.bench, files.book); // once per tick; the recipe finished, or kNone
```

`cancel` gives back the materials of everything still queued, also of the one half made.

## The screen

`assets/ui/crafting_window.ui` lists the recipes with what you have and need. Fill it with `crafting::fill(vm, bench, files, ctx.strings)`, set `vm.open`, and handle `crafting.craft`: the action's list index is the recipe.

A button press reaches only this PC: send it to the simulation as a command (`mealkit::sim::sendCommand`, the row number in it) and act on it in `World::step()`, so every player sees the same result.

## Version history

- 0.1.3: the game text in Japanese, Chinese (Simplified and Traditional), Spanish, French, German and Brazilian Portuguese (machine translated)
- 0.1.2: the docs say what a respawn resets on `kind Pawn`, and how to keep it
- 0.1.0: first version
