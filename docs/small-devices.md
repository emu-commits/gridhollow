# Gridhollow on a small ARM device

A Linux build that draws straight to the screen and reads keys from the kernel.
It needs no desktop, no X and no SDL. The layout is 320x170, made for the
M5Stack CardputerZero class of device (see `targets.md`). It has been run on ARM
servers in the cloud, not yet on the device.

    ./gridhollow -wad gridhollow.wad -fb /dev/fb1 -input /dev/input/event0 -save .

- `-fb`: the display. On a CardputerZero-class board the small LCD may be `/dev/fb0` or `/dev/fb1`.
- `-input`: the keyboard; `cat /proc/bus/input/devices` lists them.
- `-save`: a folder for the run and the settings.
- `-screen full`: the 320x200 layout instead, for other displays.

Your user must be in the `video` and `input` groups. The build is the
`gridhollow-linux-arm64` file on each green run under Actions, or run
`make native` on the device.

## Keys

Everything is on single letters, so a 46-key board needs no Fn combinations.

| Key | Does | Key | Does |
|---|---|---|---|
| W, S | step forward, back | I or B | bag |
| A, D | step left, right | L | messages |
| Q, E | turn left, right | M or Tab | map |
| F or Ctrl | fire | 1 to 7 | weapons |
| Space | use, open | Esc or \` | menu |
| Z or X | wait a turn | Enter | choose |

Arrow keys work too: up and down step, left and right turn. In menus, W and S
move and Enter, Space or F chooses.
