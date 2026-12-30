<div align="center">

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="art/banner_dark.png">
  <img src="art/banner_light.png" alt="JSRF Blackbook" width="620">
</picture>

</div>

**A modding tool for Jet Set Radio Future.** Repaint its textures and graffiti, swap its models, replace its music and sounds, and edit its stages, right in your game folder. For Windows and Linux (Steam Deck included).

It edits the game's own files in their own formats, for [JSRF Rewired](https://github.com/Miggas/JSRF-Rewired) and the older [JSRF recomp](https://github.com/Miggas/JSRF-Recomp). You need your own copy of the game: none of its files are included.

- **Textures and graffiti:** export and import as PNG, or paint on them here, on the picture or straight on the 3D model.
- **Models:** export to Blender and import back, rigged characters included; materials and colours.
- **Character stats:** stamina, cans, speed, jumping, turning, damage and more, for each character.
- **Save game:** characters, souls, tapes, graffiti, records, the time played, and a jump to any chapter.
- **Stages:** the whole stage in 3D. Move, copy and delete props and pieces of the map, draw grind rails, paint what each surface does, and cut openings into walls.
- **New stages:** blank, a copy of one, or your own map from an `.obj` file, with ways in and out.
- **Missions:** graffiti, spray cans, souls, spawns, ways out, cameras, parked cars and the crowd, changed in the whole story or in a single mission.
- **Sounds and music:** listen, export, and replace with a WAV of any length.
- **Safe to try:** the original of every file you change is kept, and one button puts it all back.

**Contents:** [Start](#start) · [Textures and graffiti](#textures-and-graffiti) · [Models](#models) · [Character stats](#character-stats) · [Save game](#save-game) · [Stages](#stages) · [New stages](#new-stages) · [Missions](#missions) · [Sounds and music](#sounds-and-music) · [Build](#build) · [Support](#support) · [Credits](#credits)

## Start

1. Put `jsrf_blackbook` in the game folder, beside `Media`, and start it: it finds the game by itself. (It does in the JSRF recomp's launcher folder too.) Anywhere else, press **Choose...** and pick the game folder.
2. Pick a tab and a file: Characters, Graffiti, Stages, Missions, Objects, Cutscenes, Menus & HUD or Sounds.

A change is saved into the game's file. Before a file's first change, its original is copied to `Blackbook files/mod_backups` in the game folder. **Restore original** puts back one file, **Restore all** every one. Everything the tool makes (backups, edits, exports) is in `Blackbook files`.

> Coming from JSRF Mod Tool (m30 or older)? Your `modTool files` folder is renamed to `Blackbook files` the first time you start this version, with your backups in it. Don't go back to the older tool after that: it won't find them.

## Textures and graffiti

- **Export PNG** saves the texture to `texture_edits`. Edit it in any image editor, save it under the same name and press **Import PNG**. You can also drop an image on the window: PNG, TGA, JPG, BMP, GIF or PSD. Transparency is kept.
- **Paint** opens the painter: brush, eraser (back to the original), picker and fill, with size, hardness, opacity and a colour chooser. The wheel zooms, a right drag moves the view, Ctrl+Z and Ctrl+Y undo and redo. You paint on a full-quality copy, compressed once when you save.
- **Resize** makes the painting 2, 4 or 8 times bigger, for finer detail.

**Sizes.** Textures in `.dat` files can grow: import a square image of 512, 1024, 2048 or 4096 pixels. Other sizes are fitted to the texture's own. Graffiti can be up to 4 times their original width and height, and an image of another shape is centred on a transparent background. Bigger graffiti are made for the JSRF recomp (v310k and later); the original game can't read them.

## Models

The 3D view shows the models that wear the picked texture, or all of the file's with **All**. Drag turns, right drag moves, the wheel zooms. **Wires** shows the triangles on the model and the texture. With **Paint** ticked you paint straight on the model (a middle drag then turns it).

- **Export** writes an `.obj` with its texture, and an `.smd` with the skeleton and weights (it needs Blender's Source Tools add-on), into `model_exports`.
- **Import** reads whichever of the two you saved last, or drop one on the window. Keep the material names (`mat0`, `mat1`...). An `.smd` keeps its own weights; with an `.obj` they are taken from the nearest original vertices, which is fine for a character edited in place. At most 65535 vertices.
- **Materials:** colour and kind of shading for each part, previewed in the 3D view.
- **Bounds:** the sphere the game draws the model within. If a bigger model disappears too early, press **Fit** or **Bigger**.

## Character stats

**Character stats...**, at the top of the **Characters** list, has the numbers behind each character: stamina and cans, speeds, jump time, how hard they fall, turning, how near a rail has to be, and what each kind of hit takes. **Advanced** has the finer ones: slopes, the air, half-pipes, walls, and moving with the invincible item.

Drag a number, or click it to type one. What's changed is amber, with the game's own number beside it. **Undo** (Ctrl+Z) takes changes back one by one, **All as in the game** all of a character's. **Save** (Ctrl+S) writes them; the game reads them when it loads the character.

How high a jump goes (2 m) and how long a boost or a wallride lasts aren't there: they're in the game's program, the same for everyone. Characters that follow a recorded run use the game's built-in numbers, not these.

## Save game

The **Save game** tab opens JSRF Rewired's save, `Savegame/JSRFDATA.SAV` in the game folder. **Open another...** finds one anywhere else, like the older recomp's. Close the game first: it could write its own over yours.

- **Story:** the time played, the Garage's song, and **Go there**, to the start of any chapter. You begin in the Garage (Shibuya Terminal in chapter 5), with whoever has joined by then; chapters 2 to 8 can start with their opening scenes. To play a chapter again, leave **Clear the graffiti** ticked.
- **Characters:** who can be picked.
- **Stages:** graffiti sprayed, souls and the mystery tape, stage by stage, all or none. **One soul at a time** has them by their number in the Graffiti tab.
- **Graffiti you spray:** the one in use for each size.
- **Test runs:** the best five of each: time or points, character and rank.

**Save** (Ctrl+S) writes it, and keeps what it was in `Blackbook files/save_copies`: **Put this copy back** brings any of them back. **Restore all** doesn't touch your save. If the game has saved in the meantime, nothing is written over it.

A save from a console or an emulator is signed with a key of its own: it can't be changed here. The volumes aren't there, as JSRF Rewired keeps them in its settings.

## Stages

Pick a stage to open it in 3D. Drag to look around, W A S D to move (Shift is faster), Q and E for down and up. Point at anything to see what it is. **F1** lists every key.

**One kind of thing at a time.** The panel has a button for each: **Map**, **Rails**, **Collision**, **Graffiti**, **Cans**, **Souls**, **Spawns**, **Ways out**, **Cameras** and **Traffic** (keys 1 to 9 and 0, in that order). A click picks only what's of that kind, and the panel has only its options. The rest stays in view; **View** hides it.

**Where you came from says what changes**, and the line at the top of the panel says it too:

- **From Stages**, a change is made in every story mission that has the same thing: move a spawn, and it's moved in all of them. What's added goes into all of them, and a way out leads to each chapter's own mission of the stage it goes to. What a mission has of its own stays as it is. Test runs, tutorials and versus modes are apart: with one of those shown, the change is for all of its kind.
- **From Missions**, it's made in that mission only. The map, the rails and the collision are the stage's, the same in all its missions, so their buttons are only there from **Stages**.

**Map: props and map pieces.** Click one to pick it; Shift+click picks more pieces of the map. Move it with the mouse (G) or type its place, turn it (`[` and `]`), copy it (Ctrl+D) or delete it (Del). A piece's collision and rails go with it. **+ Touching** and **+ Inside** pick what belongs to it, like a roof's posts.

**Rails.** Press **Draw a rail** (R), click along surfaces, then **Finish rail**.

To change a rail that's already there, click it. You can then:
- set what it is (the table below),
- drag its points over the stage's surfaces (hold Shift to keep their height), or type their place,
- add points before or after the picked one, or delete it (Del),
- raise and lower the point or the whole rail (Page Up / Page Down),
- delete the rail (Del, with no point picked).

What a rail is:

| Part | Choices | In the view |
| --- | --- | --- |
| Material: its grinding sound | Metal, Concrete, Cable | amber, blue, pink |
| Points | 10 or 500 | 500: wide, with a white middle |
| Half-pipe edge | off or on, and the side the pipe is on | dashed |

Some plain railings in the game are marked as half-pipe edges too; without a half-pipe beside them it does nothing.

**Collision: surfaces.** The game tells what you can skate, wallride or bump into by the type of each surface, not by how it looks. Press **Paint** (F) to see them in colour, pick a type and click: what's white under the mouse becomes that type. A click takes one face (a triangle). To paint more at once, set **A click takes** to the surface round it, up to a sharp edge, or everything joined to it. Alt+click takes the type of what's under the mouse. Only the type changes, not the shape: a flat wall painted Half-pipe is still flat.

**Collision: shape.** What you skate on and bump into is its own set of faces, apart from what you see. **Shape** (H) shows them and changes them:

- Click a face, Shift+click for more, or set **A click takes** to the surface round it. **Delete** (Del) takes them out: what's seen stays, and you go through it.
- Click a corner of a picked face to move it: with G, Page Up and Page Down, or by typing its place and **Put it there**. Every face that meets there goes along. Only the collision moves.
- **A box here** puts a box into the wall you clicked, or on the floor. Set its size, turn it with `[` and `]`, move it with G. **Cut it out** makes an opening of it, in what's seen too if that's ticked: **closed** (with a floor, walls, a ceiling and an end), **open** (without the end, to go right through) or **only the hole**. **Make it solid** makes a block of it. Its sides take the look of the ground there, or else of the wall.

For a way to another stage: cut a closed opening into a wall, then choose **Ways out**, look into it and press **Add a way out**.

These changes are saved at once, and can only start with everything else saved. **Undo** takes them back one by one, until you leave the stage. Rails, props and see-through shadows aren't cut.

**Save** (Ctrl+S) writes the stage, **Undo** is Ctrl+Z. **Export as .obj** writes its models, collision and rails to `stage_exports`.

## New stages

**New stage...**, at the top of the **Stages** list, makes one:

- **Blank stage:** a floor with a box, a low box, a wall, a ramp and a quarter pipe on it, to copy, move and delete. Its sky, light and music are those of the stage and mission you pick. It has a mission with nothing in it: one way out that leads back to that mission, which you also come in by, and you're put back when you fall off.
- **Copy one there is:** the whole stage, and one of its missions with all that's in it.
- **From an .obj file:** a map made in Blender or any other 3D program: see below.

**Its number** is one of those the game can load and has no stage for. The game picks a stage by its mission, so the new stage gets a mission too, in the same chapter as the one you picked. To get there, open a mission of that chapter, **Add a way out**, and choose the new stage's mission in **Leads to**. A way out never changes the chapter: choose the new stage from a mission of another chapter, and it gets a mission for that one too.

A new stage has no map on the pause screen, which may show another place's name, and what's sprayed on two new stages can be mixed up in a saved game: the game keeps no place for them. Souls can't be added.

**Delete this stage**, under **Files** in the stage's panel, removes it and its missions. The missions that lead there have to lead elsewhere, or be closed, first.

### From an .obj file

Choose the file, or drop it on the **Stages** list. The window says how big the map will be in the game: somebody there is 18 high. **Scale** starts at 10, for a map made in metres. From Blender, export with materials and leave the axes as they are (Y up); faces don't have to be triangles. **Z is up in it** is for files that have it so. **Mirror it** and **Seen from both sides** are for maps that come out the wrong way round or full of holes.

- **Textures** come from the .mtl file beside it (PNG, JPG, TGA, BMP), made square and up to the size you pick. One with transparent parts is seen through. A map can have 240, each used by any number of faces. A material without one gets its colour.
- **Collision** is made from every face, by the way it faces: floor, wall or ceiling. A detailed map should have a simpler one of its own: in `name_collision.obj` beside `name.obj`, or as objects in the same file with `collision` in their name, along with `nocol` in the names of what's only seen. Where too many faces are close together the game can stop (JSRF Rewired p300 and later don't), and you're told when it's far more than its own stages have.
- **Names** of objects or materials say more: `halfpipe`, `wallride`, `stairs`, `ramp`, `untouchable`, and `surf_` with a number for a surface by its number.
- **Rails** are lines (edges without faces), in the file or in `name_rails.obj`: metal, or `concrete` or `cable` by the object's name.
- **The start** is where an object called `Spawn` is, or on a low floor near the middle with room round it. Everything else a mission has is added in the tool: it starts with one way out, back to the mission you picked.

When you change the map in the other program, import it again and pick the same stage under **Its number**: the map is put in place of the old one, and its missions stay as they are. Changes made to the map in this tool are lost.

**Export as .obj** writes a stage in the same way, so one of the game's can be taken out, changed and put back as a new one.

## Missions

What happens on a stage is in its missions, not in the stage. Pick one, by chapter or in the test runs, tutorials and versus modes, to open its stage with the mission's own things on it: graffiti, spawns, exits, spray cans, graffiti souls, cars and the crowd's paths. The list under the panel's buttons switches between the stage's missions. A change is in that mission only; for all of them, open the stage from **Stages**.

**Graffiti** are the ones the mission has you spray, coloured by size. Every mission of a stage lists all of its graffiti but uses only some: many appear only from chapter 7, and in fights and races there's just the paint already on the walls (grey). Tick **Those not in this mission** to see the rest. Click one to pick it: the white box is where it can be sprayed from, the yellow marks where each spray goes.

- **Add one**: with nothing picked, choose a size and click a wall. Ctrl+D adds another of the size of the one picked.
- **Move** (G): it follows the mouse over walls and floors, facing as they do. Click to drop it; right click puts it back. Drag to look around meanwhile. `[` and `]` turn it, Page Up and Down slide it.
- **SS, S, M, L, XL**: another size, in the same place, with as many sprays as that size takes.
- **Remove** (Del).
- **In mission ...**: ticked when the picked one is in the mission shown. Untick it to take it out of that mission alone, also from **Stages**; tick it to put it back, or to give the mission one of **Those not in this mission**. It has the same place and size as in the others. Pick another mission in the list and it stays picked. Fights and races, where nothing is sprayed, don't have the tick.
- **Put it in all**, from **Stages**: for one that only some of the missions have. One that a single mission has, as it was added there, goes into all of them by itself when it's changed from **Stages**.

Its paint is cut to fit where it lands, as the game's own are: over ledges, signs and pipes, round corners and curves, and only where there's a wall. The panel says how much of it has none, and it's red when that's most of it. It doesn't go on props, which can be knocked over. A graffiti stop only goes on flat ground. Its marks go in front of the walls it lands on. Put it where the player can get to: up to about 45 above the ground, it can be sprayed from the ground.

A new graffiti appears with those that most of the stage's missions use. The game's save has room for 77 in each stage; the fullest has 65. A mission that waits for graffiti to be sprayed keeps at least one.

**Spray cans** are posts in their colour: yellow gives 1 can, blue 5, and red gives health. Click one to pick it.

- **Add some**: with nothing picked, choose a colour, then click wherever one goes, as many as you like. Esc or a right click stops. Ctrl+D adds more like the one picked.
- **Move**: G, then click where it goes; it keeps its height over the ground.
- **Height** is how far over the ground it is, also while moving one or adding some. Page Up and Page Down change it by 1, or by 10 with Shift. The game's are mostly at 8.
- **Yellow**, **Blue**, **Red** change what it is, and Del removes it.

**Graffiti souls** are white crosses. Click one to see which graffiti it gives, by its number in **Graffiti**.

- **Move**: G, then click where it goes. Page Up, Page Down and **Height** raise and lower it.
- **Its camera**: when a soul appears, the game shows it from there: the yellow line is the camera's way. It moves with the soul, and turns or comes nearer when a wall is in the way; a red line means one still is.
- **Moving its camera**: C, or a click on the line's big end, then click where it stops; Page Up and Page Down raise and lower it meanwhile. [ and ] turn it, and its direction, how far and how high it stops, and how far it starts can be typed. **Put it where I'm looking from** takes the view's place, and **Look from it** shows what it will see. It always looks at the soul.
- A soul itself has no direction: the game draws them all the same way round.

From **Missions**, a soul moved is in another place in that mission alone. Souls can't be added or removed: the game has a fixed set for each stage, and counts them.

**Spawns** are green posts, with an arrow the way you face; yellow ones are where you skate to by yourself, on coming in or when turned back at a closed way. Purple ones, with **Fall-out areas** ticked, are where falling out puts you back. Point at one to see its number, the one **At spawn** goes by for a way out; click it to see what the game uses it for too.

- **Move**: G, then click where it goes. Page Up, Page Down and **Height** raise and lower it. One you come in at has two ends, its place and where it skates to: each is moved apart, and it keeps facing its way.
- **Turn**: [ and ], **Direction**, or **Face my way** for the way the view looks. **Look from it** goes behind it.
- Several are often on the same spot, and are moved together.

They can't be added or removed by themselves, as the game goes by their numbers: only a new way out brings its own. A graffiti stop that is moved doesn't take along the spawn you come back at.

**Trigger lines** (yellow, in **Ways out**), **Fall-out areas** (purple, in **Spawns**), **Parked cars** (blue) and **The crowd** (pink, both in **Traffic**) are picked with a click too, and moved with G, Page Up, Page Down and [ ].

- **Trigger lines** do something when crossed the way their arrow points: the panel says if one is an exit, and to where, or turns you back. **Crossed facing** is that way; add 180 to turn one round. Its sides can be made longer or shorter, and a picked one's corners moved. They can't be removed: the game goes by their numbers.
- **Ways out** are trigger lines that lead to another mission. **Leads to** chooses which, of the same chapter, and **At spawn** where you come in. **Add a way out** puts a new one where the middle of the view is, as wide as the space between the walls there, up to 200. **Make it a way out** turns another line into one (what it did before is gone), and **Close this way out** makes it lead nowhere. These save at once; Undo doesn't take them back.
- A new way out has what the game's have: a **spawn** to come in at, skating from it, a place to skate off to when you leave, and a **camera** that watches both. They go along when the line is moved or turned, stopping short of walls, and can be moved on their own like any other. One without them has a button, **Add its spawns and camera**. If it leads to a stage made here, that stage's way back leads to it; with more than one way in, **Its way back: to here** chooses.
- **Fall-out areas** put you back at their purple post. Their corners can be moved, areas removed (Del), and more added (Ctrl+D) that go to the same post. One under a floor is picked by its line to the post.
- **Parked cars**: **Add a car** when nothing is picked, or Ctrl+D for more like one. **Model** changes which car it is. One put on a slope lies along it.
- **The crowd**: **Add somebody**, or Ctrl+D. **Who** and **Doing** are the game's own numbers (0 to 5 walk, 6 to 25 mostly stand). Click a point of a picked path to move it, cut it, or add another after it.

What's shown of cars and people is where they are, not their models.

**Exit names** (green, in **Ways out**) and **Cameras** (grey) are boxes that work while you're inside them. Click one by its edges, its sides from outside, or its camera. G moves it, Page Up, Page Down, [ and ] too, and its length, width and height can be typed.

- **Exit names** show the big sign with the name of a place, and an arrow that turns to a point, usually at the way out. The list has the game's signs; the last is the one without an arrow, for a way that's closed. C, or a click on the point, moves where the arrow turns to.
- **Cameras** show you from a place of their own. One **stands there**, **slides along** a line across from you, **keeps as far from you** wherever you go, or **glides there** in some seconds.
- **A camera's direction**: it always looks at you, so **Faces** swings it round the box to look that way, and **Away** and **Up** are from you, were you in the middle. C, or a click on the camera, puts it on the mouse; **Put it where I'm looking from** takes the view's place, and **Look from it** shows what it sees.
- The camera or the point goes along with its box unless you untick it.
- While you're in one camera's box, another's over it does nothing until you've left both.

They can't be added or removed by themselves either: only a new way out brings a camera.

## Sounds and music

Click the waveform to play from there. **Export WAV** and **Import WAV** (or drop one on the window) work for the game's sounds, its music, ambience and Professor K. A new sound can be any length and rate: it is converted to what the game uses. If the original song loops, the whole new song loops; tick **Loop when playing** to hear how.

## Build

- Windows: `build.bat`
- Linux: `./build.sh` (needs SDL2, which SteamOS and desktop Linux have)

Both download the compiler (Zig) into `deps/` the first time.

## Support

If you like the tool, you can support it on [Ko-fi](https://ko-fi.com/miggas).

## Credits

- [JSRF ModTool](https://github.com/neodoso/JSRF_ModTool) and the [jsrf-inside](https://jsrf-inside.blogspot.com) blog by neodoso: the file formats. This is a separate tool, written from scratch in C, with no code taken from it.
- [Jet2](https://github.com/2Jet2Set/Jet2), the decompilation of the game: what a rail's and a surface's flags mean.
- [Nuklear](https://github.com/Immediate-Mode-UI/Nuklear), [SDL2](https://www.libsdl.org) and [stb](https://github.com/nothings/stb).

Jet Set Radio Future belongs to SEGA. This project isn't affiliated with SEGA.
