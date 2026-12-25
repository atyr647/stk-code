# Test: drawing one race frame with Tiny3D

Question: how much faster would [Tiny3D](https://github.com/HailToDodongo/tiny3d)
(MIT) draw what the port draws now with libdragon's OpenGL?

Method: log every 3D draw of one Snow Peak race frame (vertices, triangles,
textures as the console holds them, matrices, materials, ambient light), then
draw exactly that in a small ROM, with OpenGL (`T3D=0`) or Tiny3D (`T3D=1`).

Result (ares, 93 draws, 5997 triangles, 39 textures, average of 60 frames):

| | CPU and drawing until done |
|---|---|
| libdragon OpenGL | 76.3 ms |
| Tiny3D | 23.6 ms |

Screenshots match apart from offsets of a pixel or two and a stronger blue
decal on one distant building (cause not looked into). Not run on hardware.

Not a renderer: one frozen frame, converted when the ROM starts; no fog,
animation, particles, directional light or HUD.

Things a real Tiny3D path has to do, found here:
- store each mesh relative to its centre with a scale of at most 64, or fixed
  point matrices move geometry visibly (a shadow slid out from under a kart);
- split meshes so texture coordinates stay within 16 bits;
- cull front faces (STK's winding).

## Run

    ./capture.sh snowtuxpeak <client build dir> <assets dir> <out dir>
    ./convert.py <out dir>/capture/race_snowtuxpeak.log filesystem/frame.bin
    make T3D=0 T3DDIR=<tiny3d>; make T3D=1 T3DDIR=<tiny3d>   # N64_INST set
    ../../tools/ares_run.sh test1.z64 shot.png    # timings in shot.log
