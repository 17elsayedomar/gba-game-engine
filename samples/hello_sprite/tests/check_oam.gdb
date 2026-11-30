# Reads sprite entry 0 from the real OAM of a running mGBA, after the scene loaded.
# Normally run through tests/check_oam.py. By hand: start mGBA with its GDB server
# (mGBA.exe -g hello_sprite.gba; the mgba-sdl.exe build ignores -g), then
#   arm-none-eabi-gdb -batch -x tests/check_oam.gdb build/hello_sprite.elf
# Expected: attr0 = 0x003c (Y = 60, square), attr1 = 0x4064 (X = 100, size 1),
#           attr2 = 0x0400 (tile 0, priority 1, palette bank 0),
#           entry 1 attr0 = 0x0200 (hidden).
set pagination off
target remote 127.0.0.1:2345
# The first call of wait_for_vblank happens right after gen::init() loaded the scene.
break gbe::wait_for_vblank
continue
printf "OAM0 attr0=0x%04x\n", *(unsigned short*)0x07000000
printf "OAM0 attr1=0x%04x\n", *(unsigned short*)0x07000002
printf "OAM0 attr2=0x%04x\n", *(unsigned short*)0x07000004
printf "OAM0 y=%d x=%d\n", *(unsigned short*)0x07000000 & 0xff, *(unsigned short*)0x07000002 & 0x1ff
printf "OAM1 attr0=0x%04x\n", *(unsigned short*)0x07000008
printf "DISPCNT=0x%04x\n", *(unsigned short*)0x04000000
# mGBA cannot "detach"; disconnecting leaves the emulator to be closed by the caller.
disconnect
