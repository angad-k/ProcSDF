# From distances to triangles

ProcSDF has no triangles. A scene is one function that says how far away the closest surface is from any place, and the picture is made by walking along rays with it. 3D printers, Blender and game engines want triangles, though. **Export > 3D model** makes them, and this page explains how.

The code is in [`MeshExporter.cpp`](../ProcSDF/Rendering/MeshExporter.cpp), and the part that runs on the graphics card is in [`mesh.fs`](../ProcSDF/Rendering/Shaders/mesh.fs).

## The idea

A signed distance function (SDF) gives a number for every place `p`:

- `d(p) > 0`: outside, and the surface is `d(p)` away
- `d(p) < 0`: inside
- `d(p) = 0`: exactly on the surface

So the surface is wherever the sign changes. We put a grid over the scene, look for the sign changes, and build triangles there. The method is called **dual contouring** ([Ju, Losasso, Schaefer and Warren, 2002](https://www.cs.wustl.edu/~taoju/research/dualContour.pdf)). This is what it does in 2D:

![The three steps in 2D](sdf-to-triangles.svg)

1. Measure the distance at every point of the grid. Pink points are inside.
2. Where one end of a grid line is inside and the other one outside, the surface goes through it. Find that place, and the direction that the surface faces there (its **normal**).
3. Put one corner into every cell that the surface goes through, where it fits those normals best. Then connect the corners of neighbouring cells.

In 3D, cells are cubes, and the lines between corners become quads.

### Why not marching cubes?

Marching cubes is the better known method. It puts its corners *on the grid lines*, so it cuts off every edge and corner that lies inside of a cell. Boxes that are turned come out with chewed edges. Dual contouring puts its corners *inside the cells* and knows the normals, so a box keeps its sharp edges, whichever way it is turned.

## Step by step

### 1. How big is the scene?

Most shapes know their size, so the scene gets a box around it (see [`Extent.cpp`](../ProcSDF/Scene/Extent.cpp)). It is measured again with a coarse grid of 32 cells, up to 8 times, until it fits tightly.

Shapes from custom code don't know their size, so the exporter searches around the place that the camera looks at, first in a big box and then in smaller ones. Scenes that go on forever, like an endless Repeat, are cut to the part around that place, and a message says so.

### 2. The grid

| Detail | Cells along the longest side, about |
|---|---|
| Low | 80 |
| Medium | 160 |
| High | 320 |

Scenes with little surface, like thin towers on a big square, get up to twice as many.

The scene's shader already knows how to measure distances, so the graphics card does the work: the distances are "drawn" into a texture and read back.

Even so, 320³ would be 33 million cells, and nearly all of them are empty. This is where distances are handy. The grid is split into **blocks** of 8 × 8 × 8 cells. If the surface is further away from every corner of a block than half of the block's diagonal, it can't go through the block, and the block is skipped. Distances from custom code can be too long, so a skipped block is measured after all when the surface next to it leads into it.

### 3. Where exactly is the surface?

For every grid line whose ends have different signs, the shader halves the line 13 times and always keeps the half with the sign change. After that it is right to 1/8192 of a cell.

Then it measures the distance at four places around that point, the corners of a tiny tetrahedron. Their differences give the normal. It also notes which object the surface belongs to.

### 4. One corner per cell

Now every cell knows a few points on the surface, `pᵢ`, and their normals, `nᵢ`. Each pair is a flat plane that touches the surface. The best corner `x` is as close as possible to all of these planes:

```
minimize   Σ (nᵢ · (x − pᵢ))²  +  0.002 · Σ |x − m|²        m is the middle of all pᵢ
```

- On a flat wall all planes are the same, and the corner sits on the wall.
- On the edge of a box there are two different planes, and the corner lands on the edge.
- In the corner of a box there are three, and it lands in the corner.

The second part is small. It keeps the corner near the middle when the planes are almost the same, because they would only meet far away. If the corner still ends up outside of its cell, it moves to the best place just inside. No two cells can have a corner in the same place that way.

Fractals like the Mandelbulb have details that are much smaller than a cell, and then the normals say nothing. Cells where a normal points the wrong way use the middle of their points instead.

### 5. Connecting them

Every grid line that the surface goes through has four cells around it. Their four corners make a quad, and the quad becomes two triangles. It can be split along either diagonal, and the one that fits the normal better wins, so that folds are where the surface has them.

### 6. Keeping it watertight

Printers need a surface without holes, where every edge belongs to exactly two triangles. Plain dual contouring breaks that where two pieces of surface go through the same cell, because they would share a corner. Here every piece gets **a corner of its own**.

One case is left. Two pieces can also go through the same side between two cells, when two opposite corners of that side are inside and the other two aren't. If both cells saw only one piece there, four triangles would meet at one edge. Then both cells connect that side the other way round, which separates the pieces.

## The files

| | STL | GLB |
|---|---|---|
| Made for | 3D printing | Blender, games, the web |
| Content | one solid | one mesh per object, with names. Objects that touch are open where they meet, and closed together |
| Up | z | y |
| Size | millimetres, the longest side as you choose, standing in the middle of the print bed | metres, one unit is one metre |
| Edges | flat triangles | smooth, but sharp where the surface turns by more than about 40° |
| Materials | none | color, roughness, metal, glass and light |
| Patterns | none | one color per corner, so they get finer with more detail |

## What to expect

- **Thin parts** vanish where they fit between the points of the grid. The exporter doesn't make them thicker, because that would change your shapes, but it tells you. It notices them by points that are close to a surface although nothing around them is closer or inside. More detail helps.
- **Thin gaps** close in the same way, and there is no message for those.
- **Things that move** are exported as they are at the moment when you start.
- **Objects inside of others** are left out, because only the outer surface counts. That includes things inside of glass.
- **Custom materials** become a rough material with their first color, because their code only makes sense in ProcSDF.
- **Fractals** come out watertight, but with crumbs on and around their surface.

The export works in small steps of about 12 milliseconds, so the app keeps running meanwhile. The Taj Mahal in high detail has about 727,000 triangles and took 1 to 3 seconds on the laptop it was made on.
