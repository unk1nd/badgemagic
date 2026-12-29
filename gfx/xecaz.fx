# The XECAZ loop, drawn by the badge itself (tools/fxscene.py gfx/xecaz.fx)
rate 76
image logo xecaz_still.png
image big  xecaz_big.png
image text  fps76_text.png
image check checker16.png
image edge  xecaz_edge.png
text  line  My badge is built diffy!
text  since Hacking since 1983
text  sauce Sauce at: https://github.com/xecaz/badge.magic.xecaz
image face  face_full.png

show  logo 2000
show  logo 1400 glitch=3
burst logo 1600
dark  300
fig8  big  5200 laps=2 rock=20 gain=1.8
dark  300
zoom  logo 2000 from=0.034 to=9 turns=1 gain=2.5
dark  400
# "76FPS" standing still over a checkerboard that turns and zooms in and out
view  check 1500 zoom=0.45,1.6 angle=0,180   tile=1 over=text
view  check 1500 zoom=1.6,0.45 angle=180,360 tile=1 over=text
dark  300
# the logo, still, with a moire of two drifting sets of rings running through and behind it
moire 3000 width=3 level=4 laps=1 over=edge through=1
dark  300
# plasma; after a second the line scrolls through from the right and is gone before the end
plasma 7800 level=6 over=line scroll=1 wait=1000 tail=800
dark  300
# a flight into a tunnel with chequered walls; its far end wanders about
wormhole 3000 squares=12 speed=1 twist=1 laps=1 depth=22 curve=3
dark  300
# two turning cubes of wire fly at each other, meet in the middle and bounce back
cubes 4000 count=4 size=2.6 bounces=4 spin=1
dark  300
# a chequered board stretched up and down by a wave; the line scrolls through
checkwave 6500 cell=6 stretch=0.75 level=4 over=since scroll=1 wait=800 tail=700
dark  300
# two logos zoom in from one pixel, turning opposite ways, one over the other
zoom  logo 3000 from=0.034 to=9 turns=1 gain=0.6 twin=1
dark  300
# the logo swings like a door about the upright line through its middle: X towards the viewer, then Z
hinge logo 3000 angle=72 swings=2 zoom=1 dist=40 gain=1.25
dark  300
# a line of text riding on a wave
sine  sauce 9900 zoom=0.82 amp=1.3 length=26 speed=1 gain=1.5
dark  300
# the same lying down: the top comes towards the viewer, then the bottom
hinge logo 3000 axis=h angle=65 swings=2 zoom=1 dist=16 gain=1.25
dark  300
# two logos fly in from the left and the right, through each other and out
cross logo 2000
dark  300
# from the black of the left eye, turning and zooming out to both eyes; then held
view  face 6000 zoom=24,0.333 angle=720,0 start=-29,-1
view  face 1500 zoom=0.333,0.333
dark  300
