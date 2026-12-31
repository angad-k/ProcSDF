# ProcSDF

![Logo](Assets/logo.png)

| Nope. This wasn't rendered in ProcSDF (yet :p) but in Blender. Hopefully we'll be able to render something like this in ProcSDF pretty soon. Godspeed, I guess.

| Update: we got there. This one is the Logo example, straight out of ProcSDF.

![The logo made in ProcSDF](Assets/ExampleRenders/logo.jpg)

---

# What is ProcSDF ⁉️

An **open-source**, **procedural**, **node-based**, **raymarched** 3D creation tool.

- It's open-source. Though this has started as a final year BTP project as a part of our CSE coursework, we plan on making it a community-driven project once the BTP is done with.

- It's procedural and node-based. Everything happens through nodes. The node workspace is your playground; add primitives, translate them, rotate them, perform operations and set up materials - all in the workspace. Every change shows up right away.

- It's raymarched. Think raytracing, but more fun. Check out [this very fun blog](https://michaelwalczyk.com/blog-ray-marching.html) to know more about raymarching. Other than that [Inigo Quilez](https://iquilezles.org/)'s resources on raymarching are always a godsend. 

# How to run ProcSDF? ⚡

Open [sdf.angadkambli.com](https://sdf.angadkambli.com) in your browser. There's nothing to install.

There's a Windows version too. The [latest release](https://github.com/angad-k/ProcSDF/releases/latest) on GitHub has a zip file with the executable and some other useful files to get you started. That one is still from our BTP days, so for the newer features, build it yourself.

Feeling nostalgic? ProcSDF as we made it for our BTP lives on at [sdf-archive.angadkambli.com](https://sdf-archive.angadkambli.com).

# How to build ProcSDF? 🔨

- For Windows, open `ProcSDF.sln` in Visual Studio and build it.

- For the browser, get [Emscripten](https://emscripten.org/docs/getting_started/downloads.html), CMake, Ninja and Node.js. Then run this and open http://localhost:8080

    ```
    emcmake cmake -G Ninja -B build-web -DCMAKE_BUILD_TYPE=Release
    cmake --build build-web
    node web/serve.mjs build-web/site
    ```

- Everything that gets into `main` is [built, tested and deployed](.github/workflows/build.yml) automatically.

# Tell me more about ProcSDF❗

- The GUI's made in the friendly neighbourhood GUI library - **ImGUI**. Check it out [here](https://github.com/ocornut/imgui).

- The pipeline and rendering stuff is handled in **OpenGL**.

- Features :
    - Primitives, Operations on them, translations, scaling and rotations. Operations can blend, so things melt into each other.
    - Twist, bend, repeat and mirror anything. Copies can differ by chance, so a few nodes make a whole city.
    - Click something in the picture to move, turn or resize it right there.
    - Any number can move. Click the wave next to it and pick a motion. It loops perfectly.
    - Materials like glass, metal, candy and lit windows, a sun with soft shadows, and haze.
    - Adding your own custom SDFs and materials (it's just GLSL!), with an editor that shows changes while you type.
    - 3D text, also in Hindi and Japanese.
    - Saving your loops as MP4 videos.
    - Exporting 3D models as STL for 3D printing or GLB for Blender and games. [Here's how distances turn into triangles](docs/sdf-to-triangles.md).
    - Undo, redo and autosave, so go ahead and break things.
    - Surprise me and Remix, for when you have no idea what to make.
    - Sharing a whole scene as a link.

- The name doesn't have much thought to it. Though it does have a nice ring to it. We were working on making a procedural node based 3D edition software that uses SDFs and so, comes the name **ProcSDF**

### Check out <a href= "https://www.angadkambli.com/ProcSDF/" target="_blank">this document</a> to read up on ProcSDF in more detail. We made it as a our final report for the university project but works well in introducing the reader to everything there is to be known about ProcSDF - from implementation to usage.

# What can I make with ProcSDF? 👀

Maybe something like the following images!

![Glass blobs](Assets/ExampleRenders/blobs.jpg)

![Rubber duck](Assets/ExampleRenders/rubber_duck.jpg)

![Donut](Assets/ExampleRenders/donut.jpg)

![Mandelbulb](https://github.com/angad-k/ProcSDF/blob/main/Assets/ExampleRenders/Mandelbulb1.png)

![](https://github.com/angad-k/ProcSDF/blob/main/Assets/ExampleRenders/abstract.png)

![](https://github.com/angad-k/ProcSDF/blob/main/Assets/ExampleRenders/lightexp.png)

![](https://github.com/angad-k/ProcSDF/blob/main/Assets/ExampleRenders/metals_10.png)

![](https://github.com/angad-k/ProcSDF/blob/main/Assets/ExampleRenders/metals_250.png)

![](https://github.com/angad-k/ProcSDF/blob/main/Assets/ExampleRenders/saturn.png)
