# UnkinD 2: my scene for the showcase
rate 76
image name   unkind_name.png
image froste froste_head.png
image heart  story_heart.png
image head   story_head.png
image flag   flag_norway.png
image ship   more_ship.png
image hack   hackeriet_plate.png

# the logo of bendiksens.net as a solid thing turns, with nothing behind it
act logo_3d_clean 11000
# a broken neon sign in a thunderstorm
stage name 6500 bg=storm  front=neon  level=8
# Froste is teased with a laser pointer ...
story dot head 9000
# ... and answers with lasers of a different kind ...
stage froste 6500 bg=shock front=pop  level=4 eyes=5,6,13,6
# lightning between the plus and the minus of the hackeriet.no logo
story poles hack 9000
# the flag of Norway in the wind, seen from above
story cloth flag 8000
# a longship rides out a storm
story ship ship 8000
# a heart stops, and is brought back
story pulse heart 6500
# a fuse burns down to a bomb
act bomb 6600
# 40C3 pressed into metal, and a lamp that wanders over it
act 40c3_bump 8000
